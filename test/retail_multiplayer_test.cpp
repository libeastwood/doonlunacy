#include "LiveGraphics.h"
#include "Application.h"
#include "CampaignCheckpoint.h"
#include "GameMan.h"
#include "Network/MatchOrders.h"
#include "Network/LanDiscovery.h"
#include "Settings.h"
#include "objects/BuilderClass.h"
#include "gui2/Container.h"
#include "states/Multiplayer.h"
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <iostream>
#include <stdexcept>
#include <eastwood/Exception.h>

namespace {
using Clock = std::chrono::steady_clock;
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
void render(float dt) {
    auto *app = Application::Instance();
    app->RootState()->Execute(dt);
    app->RootWidget()->draw(app->Screen(), {});
}
void spaceEvent(uint32_t type, bool repeat = false) {
    SDL_Event event{};
    event.type = type;
    event.key.key = SDLK_SPACE;
    event.key.scancode = SDL_SCANCODE_SPACE;
    event.key.down = type == SDL_EVENT_KEY_DOWN;
    event.key.repeat = repeat;
    check(SDL_PushEvent(&event), "SDL rejected the Space key");
    Application::Instance()->HandleEvents();
}
void click(SPoint point, uint8_t button = SDL_BUTTON_LEFT) {
    auto *panel = Application::Instance()->RootWidget();
    check(panel->handleButtonDown(button, point) && panel->handleButtonUp(button, point),
          "mouse click missed the match");
}
std::map<uint32_t, SPoint> destinations(GameMan &game, HOUSETYPE house) {
    std::map<uint32_t, SPoint> out;
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto &[id, unit] : group->second)
            if (unit->getOwner().getHouse() == house && unit->hasAttribute(OBJECT_UNIT) && unit->hasWeapons())
                out[id] = unit->orderDestination();
    return out;
}

SPoint yardOnScreen(const MultiplayerGame& match, unsigned seat, HOUSETYPE house) {
    auto &game = *GameMan::Instance();
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto &[id, object] : group->second)
            if (object->getOwner().getHouse() == house && object->getObjectName() == "Const Yard" &&
                match.viewport(seat).contains(object->getPosition()))
                return (object->getPosition() - match.viewport(seat).getPosition()) * BLOCKSIZE +
                       SPoint(BLOCKSIZE / 2, 56 + BLOCKSIZE / 2);
    throw std::runtime_error("missing construction yard");
}

std::shared_ptr<BuilderClass> selectFactory(const MultiplayerGame& match, unsigned seat, HOUSETYPE house) {
    KeyInput key{SDLK_F, SDL_KMOD_NONE};
    auto* panel = Application::Instance()->RootWidget();
    check(panel->handleKeyDown(&key), "factory shortcut was ignored");
    panel->handleKeyUp(&key);
    auto& game = *GameMan::Instance();
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second)
            if (object->getOwner().getHouse() == house && object->getStatus(STATUS_SELECTED)) {
                auto factory = std::dynamic_pointer_cast<BuilderClass>(object);
                if (factory && !factory->unitOptions().empty() && match.viewport(seat).contains(factory->getPosition()))
                    return factory;
            }
    throw std::runtime_error("factory shortcut did not select and center an owned producer");
}

void setLobbyPort(int x, int menuRow, const std::string &port) {
    auto *app = Application::Instance();
    click({x, menuRow + 6 * 22});
    for (char c : port) {
        KeyInput key{static_cast<SDL_Keycode>(c), SDL_KMOD_NONE};
        check(app->RootWidget()->handleKeyDown(&key), "port field rejected digit");
    }
    KeyInput enter{SDLK_RETURN, SDL_KMOD_NONE};
    app->RootWidget()->handleKeyDown(&enter);
}

// Each peer closes its private journal before publishing its final result.
// Compare only the shared turns, never the host's later solo continuation.
class PeerTurns {
    std::uint32_t last;
    std::vector<std::string> rows;
public:
    explicit PeerTurns(std::uint32_t initial) : last(initial) {}

    void record(std::uint32_t cycle, std::uint64_t digest) {
        check(cycle == last + 1, "skipped or repeated peer turn");
        rows.push_back(std::to_string(cycle) + " " + std::to_string(digest));
        last = cycle;
    }

    void publish(const std::filesystem::path& path, bool duel) const {
        // 15 setup turns, 720 replay turns, then four co-op mission turns.
        check(rows.size() == (duel ? 735u : 739u), "incomplete shared turn trace");
        std::ofstream out;
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out.open(path, std::ios::binary);
        for (const auto& row : rows) out << row << '\n';
        out.close();
    }

    void verify(const std::filesystem::path& path) const {
        std::ifstream in(path, std::ios::binary);
        check(in.is_open(), "missing peer turn trace");
        std::string line;
        for (const auto& row : rows) {
            if (!std::getline(in, line) || in.eof() || line != row)
                throw std::runtime_error("peer trace diverged at cycle " + row.substr(0, row.find(' ')));
        }
        check(in.peek() == std::char_traits<char>::eof() && !in.bad(), "invalid peer trace tail");
    }
};

void network(const std::string &role, const std::filesystem::path &portFile, std::string_view mode) {
    const bool swapped = mode == "duel-swapped";
    const bool duel = swapped || mode == "duel";
    const auto first = swapped ? HOUSE_HARKONNEN : HOUSE_ATREIDES;
    const auto second = duel && !swapped ? HOUSE_HARKONNEN : HOUSE_ATREIDES;
    const bool lostGuest = mode == "coop-timeout";
    const bool host = role == "host";
    auto &game = *GameMan::Instance();
    const int localSpeed = Settings::Instance()->GetGameSpeed();
    check(localSpeed == (host ? 5 : 3), "expected distinct local speeds");
    // One player has played a previous scenario and allocated objects before joining.
    if (host)
        check(game.LoadScenario(cityCampaignPath(1), HOUSE_ATREIDES, true, 0, true),
              "could not load earlier scenario");
    saveCityCheckpoint(8, CityDifficulty::Hard);
    saveCityCheckpoint(6, CityDifficulty::Hard, CityCampaignSlot::Cooperative);
    std::unique_ptr<MatchSession> session;
    if (host) {
        session = MatchSession::host(3, 0, swapped ? MatchHouses::HarkonnenFirst :
                                     duel ? MatchHouses::AtreidesFirst : MatchHouses::Shared, CityDifficulty::Medium, localSpeed);
        std::ofstream(portFile) << session->port();
    } else {
        unsigned port = 0;
        std::ifstream(portFile) >> port;
        check(port > 0 && port <= 65535, "invalid test port");
        session = MatchSession::join("127.0.0.1", static_cast<uint16_t>(port));
    }
    // The 720-turn replay can take longer than a single peer stall on slow
    // runners. Renew only on verified progress, never while polling a peer.
    constexpr auto stallLimit = std::chrono::seconds(45);
    auto timeout = Clock::now() + stallLimit;
    while (!session->started()) {
        session->poll();
        if (session->inLobby() && !session->localReady())
            session->confirmReady(matchContentDigest(session->mission(), session->gameSpeed()));
        if (role == "mismatched-guest" && session->error() == "Map or Python rules differ")
            return;
        if (!session->error().empty())
            throw std::runtime_error(session->error());
        check(Clock::now() < timeout, "multiplayer handshake timed out");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(role != "mismatched-guest", "incompatible guest started the battlefield");
    auto *wire = session.get();
    PeerTurns turns(wire->cycle());
    Application::Instance()->RootState()->PushState(multiplayerMenu());
    Application::Instance()->RootState()->PushState(new MultiplayerGame(3, std::move(session)));
    render(.001f);
    check(Settings::Instance()->GetGameSpeed() == 5, "match lost host speed");
    const auto size = Settings::Instance()->GetResolution();
    check(game.GetPlayer(HOUSE_HARKONNEN).getCredits() == (duel ? 7000 : 23100) &&
          game.GetPlayer(HOUSE_MERCENARY).getCredits() == 13200, "incorrect multiplayer starting funds");
    auto* match = dynamic_cast<MultiplayerGame*>(Application::Instance()->RootState()->GetCurrentState());
    check(match, "missing network match");
    const auto initialView = match->viewport(0);
    const SPoint grab{size.x / 2, size.y / 2};
    const int direction = initialView.x ? 1 : -1;
    const auto dragged = grab + SPoint(direction * BLOCKSIZE, 0);
    auto* input = Application::Instance()->RootWidget();
    input->handleButtonDown(SDL_BUTTON_MIDDLE, grab);
    input->handleMotion(dragged);
    input->handleButtonUp(SDL_BUTTON_MIDDLE, dragged);
    check(match->viewport(0).x == initialView.x - direction, "network commander could not drag the map");
    const auto house = host ? first : second;
    const auto firstFactory = selectFactory(*match, 0, house);
    check(selectFactory(*match, 0, house) != firstFactory, "F did not advance to another factory");
    KeyInput selectYard{SDLK_G, SDL_KMOD_NONE};
    Application::Instance()->RootWidget()->handleKeyDown(&selectYard);
    KeyInput road{SDLK_R, SDL_KMOD_SHIFT}, cancel{SDLK_ESCAPE, SDL_KMOD_NONE};
    auto *panel = Application::Instance()->RootWidget();
    KeyInput deploy{SDLK_D, SDL_KMOD_NONE};
    panel->handleKeyDown(&deploy); // Deploy on a yard must preserve the selection.
    check(panel->handleKeyDown(&road), "network player could not start road placement");
    panel->handleKeyUp(&road);
    panel->handleKeyDown(&cancel);
    render(0);
    check(Application::Instance()->RootState()->GetCurrentState() == match, "cancel left the network match");
    const auto original = destinations(game, HOUSE_ATREIDES);
    const auto originalGuest = destinations(game, HOUSE_HARKONNEN);
    check(!originalGuest.empty() && !applyPlayerOrder(game, {OrderKind::Stop, originalGuest.begin()->first}),
          "a commander could order another house's unit");
    if (host)
        click(SPoint(size.x / 2, 43)); // Increase the host's tax.
    else
        click(SPoint(size.x - 8, 43)); // The guest reduces its police funding.
    if (host || duel) {
        KeyInput army{SDLK_A, SDL_KMOD_CTRL};
        Application::Instance()->RootWidget()->handleKeyDown(&army);
        Application::Instance()->RootWidget()->handleKeyUp(&army);
        click(SPoint(size.x / 2, size.y / 2), SDL_BUTTON_RIGHT);
    }
    auto* app = Application::Instance();
    const char* requireView = SDL_getenv("DOON_REQUIRE_VIEW");
    const bool verifyView = requireView && std::string_view(requireView) == "1";
    bool sawEnhanced = false;
    auto advanceTurn = [&] {
        const auto turn = wire->cycle();
        // Grant exactly one turn, then pump the network without adding simulation time.
        app->RootState()->Execute(.048f);
        while (wire->cycle() == turn) {
            if (!wire->error().empty()) throw std::runtime_error(wire->error());
            check(Clock::now() < timeout, "multiplayer simulation stalled");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            app->RootState()->Execute(0);
        }
        check(wire->cycle() == turn + 1, "simulation advanced without a peer turn");
        turns.record(wire->cycle(), matchStateDigest(game));
        timeout = Clock::now() + stallLimit;
        if (turn % (host ? 7 : 11) == 0) {
            app->RootWidget()->draw(app->Screen(), {});
            sawEnhanced |= LiveGraphics::renderedInView();
            if (!host) check(!sawEnhanced && !LiveGraphics::requested(), "guest left classic mode");
        }
    };
    // Both request the same pause. A held Space key must not resume a later turn.
    if (duel) {
        KeyInput pause{SDLK_F6, SDL_KMOD_NONE};
        app->RootWidget()->handleKeyDown(&pause);
    } else {
        spaceEvent(SDL_EVENT_KEY_DOWN);
    }
    advanceTurn();
    advanceTurn();
    KeyInput faster{SDLK_KP_PLUS, SDL_KMOD_NONE}, slower{SDLK_MINUS, SDL_KMOD_NONE};
    app->RootWidget()->handleKeyDown(host ? &faster : &slower);
    advanceTurn();
    check(Settings::Instance()->GetGameSpeed() == 6, "paused peers did not apply only the host speed");
    const auto frozen = matchStateDigest(game);
    if (host) LiveGraphics::toggle();
    if (!duel) {
        spaceEvent(SDL_EVENT_KEY_DOWN, true);
        spaceEvent(SDL_EVENT_KEY_UP);
    } else if (!host) {
        KeyInput reconnect{SDLK_F5, SDL_KMOD_NONE};
        check(app->RootWidget()->handleKeyDown(&reconnect) && wire->reconnecting(),
              "guest could not reconnect during pause");
    }
    click(SPoint(size.x / 2, 43));
    for (int i = 0; i < 8; ++i) advanceTurn();
    auto hostCaption = [&] { GameMan::PlayerView view(game, first); return game.cityCaption(); };
    check(matchStateDigest(game) == frozen && hostCaption().find("Tax 8%") != std::string::npos,
          "paused battlefield changed or applied orders");
    if (!host) {
        if (duel) {
            spaceEvent(SDL_EVENT_KEY_DOWN);
            spaceEvent(SDL_EVENT_KEY_UP);
        } else {
            click(SPoint(size.x - 8, 8));
        }
    }
    advanceTurn();
    advanceTurn();
    if (host) {
        app->RootWidget()->handleKeyDown(&faster);
        click(SPoint(8, 43));
    }
    advanceTurn();
    check(Settings::Instance()->GetGameSpeed() == 7, "running peers did not change speed");
    check(hostCaption().find("Tax 7%") != std::string::npos, "guest resume did not enable host orders");
    if (host) click(SPoint(size.x / 2, 43));
    advanceTurn();
    for (unsigned i = 0; i < 720; ++i) {
        if (duel && !host && i == 40) {
            KeyInput reconnect{SDLK_F5, SDL_KMOD_NONE};
            check(app->RootWidget()->handleKeyDown(&reconnect) && wire->reconnecting(),
                  "guest reconnect shortcut did not reopen the transport");
        }
        if (!duel && i == 40) {
            // Suspend the host between turns. The guest must wait without simulating ahead.
            const auto observed = portFile.string() + ".waiting";
            if (host) {
                while (!std::filesystem::exists(observed)) {
                    check(Clock::now() < timeout, "guest failed to report the delayed turn");
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
            } else {
                const auto before = matchStateDigest(game);
                const auto turn = wire->cycle();
                app->RootState()->Execute(.048f);
                while (!wire->waitingForPeer()) {
                    app->RootState()->Execute(0);
                    check(wire->cycle() == turn && Clock::now() < timeout, "guest skipped the delayed turn");
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
                app->RootWidget()->draw(app->Screen(), {});
                check(matchStateDigest(game) == before, "guest simulated while the host was stalled");
                // This click occurs after the current turn was sent and belongs to the next turn.
                click(SPoint(size.x - 8, 43));
                check(game.policeFunding() == 75, "queued input ran before the host resumed");
                while (!wire->reconnecting()) {
                    app->RootState()->Execute(0);
                    check(wire->cycle() == turn && Clock::now() < timeout, "guest did not reconnect automatically");
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
                std::ofstream(observed) << turn;
                while (wire->cycle() == turn) {
                    app->RootState()->Execute(0);
                    check(Clock::now() < timeout, "guest did not resume the delayed turn");
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                check(wire->cycle() == turn + 1 && !wire->waitingForPeer(), "wait persisted after recovery");
                turns.record(wire->cycle(), matchStateDigest(game));
                continue;
            }
        }
        advanceTurn();
    }
    if (host && verifyView)
        check(sawEnhanced && LiveGraphics::requested(), "host did not sustain mixed presentation");
    check(hostCaption().find("Tax 8%") != std::string::npos, "host policy was not applied");
    check(destinations(game, HOUSE_ATREIDES) != original, "move order did not reach the simulation");
    if (duel)
        check(destinations(game, HOUSE_HARKONNEN) != originalGuest,
              "guest move did not reach the simulation");
    {
        GameMan::PlayerView view(game, first);
        check(game.policeFunding() == (duel ? 100 : 50), "command applied to wrong house");
    }
    {
        GameMan::PlayerView view(game, second);
        check(game.policeFunding() == (duel ? 75 : 50), "guest order did not reach its house");
    }
    if (!duel) {
        // Set up a victory on both peers, then use ordinary network input to advance.
        for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
            for (const auto &[id, object] : group->second)
                if (object->hasAttribute(OBJECT_STRUCTURE) && object->getOwner() != game.LocalPlayer())
                    object->destroy();
        game.Update(120);
        advanceTurn();
        check(game.cityMissionOutcome() == SkirmishOutcome::Victory, "cooperative victory missing");
        if (host)
            click({size.x / 2, size.y / 2});
        advanceTurn();
        check(game.cityBriefing.starts_with("Ash Quarter"), "host advanced without guest");
        if (!host)
            click({size.x / 2, size.y / 2});
        advanceTurn();
        render(0);
        check(game.cityBriefing.starts_with("Arrakeen Blackout") &&
              game.GetPlayer(HOUSE_HARKONNEN).getCredits() == 21600,
              "cooperative peers lost the mission or difficulty on advance");
        advanceTurn();
    }
    turns.publish(portFile.string() + (host ? ".host.turns" : ".guest.turns"), duel);
    std::ofstream(portFile.string() + (host ? ".host" : ".guest"))
        << wire->cycle() << " " << matchStateDigest(game);
    while (!std::filesystem::exists(portFile.string() + (host ? ".guest" : ".host"))) {
        wire->poll();
        check(Clock::now() < timeout, "peer did not finish");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    turns.verify(portFile.string() + (host ? ".guest.turns" : ".host.turns"));
    if (!duel) {
        const auto sent = portFile.string() + ".sent";
        if (host) {
            click(SPoint(size.x - 8, 43)); // Deliberately leave one sent turn awaiting the guest.
            const auto turn = wire->cycle();
            app->RootState()->Execute(.048f);
            check(wire->cycle() == turn && game.policeFunding() == 100, "pending turn ran early");
            std::ofstream(sent) << turn;
            const auto departureDeadline = lostGuest ? Clock::now() + std::chrono::seconds(105) : timeout;
            std::optional<Clock::time_point> recovery;
            while (wire->cycle() == turn) {
                app->RootState()->Execute(0);
                if (wire->reconnecting() && !recovery)
                    recovery = Clock::now();
                check(Clock::now() < departureDeadline, "shared campaign stalled after guest departure");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (lostGuest)
                check(recovery && Clock::now() - *recovery >= std::chrono::seconds(59),
                      "host advanced before allowing time for reconnection");
            check(wire->continuingAlone() && game.policeFunding() == 75, "host lost the pending order");
            click(SPoint(size.x - 8, 43));
            render(.05f);
            check(game.policeFunding() == 50, "host could not issue fresh solo orders");
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto &[id, object] : group->second)
                    if (object->hasAttribute(OBJECT_STRUCTURE) && object->getOwner() != game.LocalPlayer())
                        object->destroy();
            game.Update(120);
            render(.05f);
            check(game.cityMissionOutcome() == SkirmishOutcome::Victory, "host did not win alone");
            click({size.x / 2, size.y / 2});
            render(.05f);
            render(0);
            check(game.cityBriefing.starts_with("Cielago Watch") && wire->continuingAlone(),
                  "campaign still required the departed guest");
        } else {
            while (!std::filesystem::exists(sent)) {
                check(Clock::now() < timeout, "host did not send its pending order");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (lostGuest)
                std::_Exit(0); // Drop the process without ENet sending a quit message.
        }
    }
    if (host || !duel) {
        KeyInput escape{SDLK_ESCAPE, SDL_KMOD_NONE};
        app->RootWidget()->handleKeyDown(&escape);
        render(0);
        render(0); // Release the retired game state and its ENet host.
    } else {
        while (dynamic_cast<MultiplayerGame*>(app->RootState()->GetCurrentState())) {
            render(.048f);
            check(Clock::now() < timeout, "guest did not leave after host exit");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    check(std::string(app->RootState()->GetCurrentState()->GetName()) == "MultiplayerLobby",
          "host departure did not return to multiplayer lobby");
    app->RootState()->PopState();
    check(Settings::Instance()->GetGameSpeed() == localSpeed, "local speed lost after match");
    const auto coop = loadCityProgress(CityCampaignSlot::Cooperative);
    const bool advanced = host && !duel;
    check(coop.mission == (advanced ? 5 : 6) &&
          coop.difficulty == (advanced ? CityDifficulty::Medium : CityDifficulty::Hard),
          "wrong co-op checkpoint after leaving the match");
    check(loadCityProgress().mission == 8, "multiplayer overwrote the single-player campaign");
    if (!duel && !lostGuest) {
        // Reopen the lobby on each peer, host again and enter the saved mission.
        auto *root = app->RootState();
        root->PushState(multiplayerMenu());
        render(0);
        const int x = size.x / 2;
        const int row = std::min(size.y / 2 + 36, size.y - (10 * 22 + 55)) + 55;
        unsigned port = 0;
        std::ifstream(portFile) >> port;
        const char* discoveryTest = std::getenv("DOON_TEST_LAN_DISCOVERY");
        const bool discover = !host && discoveryTest;
        setLobbyPort(x, row, host ? std::to_string(port) : "0");
        if (!host && !discover) {
            auto paste = [&](int field, const char *text, SDL_Keymod modifier) {
                click({x, row + field * 22});
                check(SDL_SetClipboardText(text), "could not set lobby clipboard");
                KeyInput shortcut{SDLK_V, modifier}, enter{SDLK_RETURN, SDL_KMOD_NONE};
                check(app->RootWidget()->handleKeyDown(&shortcut), "paste shortcut was ignored");
                app->RootWidget()->handleKeyDown(&enter);
            };
            paste(5, " 127.0.0.1\n", SDL_KMOD_CTRL);
            paste(6, std::to_string(port).c_str(), SDL_KMOD_GUI);
            paste(6, "12x34", SDL_KMOD_CTRL); // Keep the valid port intact.
        }
        const SPoint connect{x, row + (host ? 4 : 7) * 22};
        const SPoint browse{x, row + 8 * 22};
        const auto reopened = portFile.string() + ".reopened";
        const auto firstListed = portFile.string() + ".first-listed";
        auto waitForMark = [&](const std::string& file) {
            while (!std::filesystem::exists(file)) {
                check(Clock::now() < timeout, "timed out waiting for LAN lobby");
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        };
        if (host && discoveryTest) waitForMark(firstListed);
        if (!host && !discover) waitForMark(reopened);
        std::optional<LanDiscovery> joiningObserver;
        if (discover) {
            auto alternate = MatchSession::host(1, 0, MatchHouses::AtreidesFirst);
            LanDiscovery announcer(false);
            // Begin searching just after the host broadcast, with its next heartbeat a second away.
            announcer.announce(alternate->port(), LanDiscovery::Details{1, true});
            LanDiscovery observer(true);
            bool sawLegacy = false, sawVersus = false, sawCampaign = false, sawMapName = false;
            auto browseFor = [&](int milliseconds, bool advertise) {
                const auto end = Clock::now() + std::chrono::milliseconds(milliseconds);
                while (Clock::now() < end) {
                    if (advertise) announcer.announce(alternate->port(), LanDiscovery::Details{1, true});
                    if (auto listing = observer.receive()) {
                        const auto gamePort = listing->endpoint.port;
                        if (!listing->details && gamePort == alternate->port()) sawLegacy = true;
                        if (listing->details == LanDiscovery::Details{1, true} && gamePort == alternate->port())
                            sawVersus = true;
                        if (listing->details == LanDiscovery::Details{5, false} && gamePort == port)
                            sawCampaign = true;
                        if (listing->details == LanDiscovery::Details{5, false, "Cielago Watch"} && gamePort == port)
                            sawMapName = true;
                    }
                    render(0);
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
            };
            click(browse);
            if (std::string_view(discoveryTest) == "late") {
                browseFor(4300, false); // No host is advertising to the lobby yet.
                check(!app->RootWidget()->handleButtonUp(SDL_BUTTON_LEFT, connect),
                      "empty LAN browser stopped listening and enabled direct Join");
            }
            browseFor(250, true);
            check(sawLegacy && sawVersus, "opening LAN search did not solicit a fresh host announcement");
            std::ofstream(firstListed) << alternate->port();
            waitForMark(reopened);
            browseFor(2200, true); // Repeated announcements, two ports on the same address.
            check(sawLegacy && sawVersus && sawCampaign, "LAN advertisements lost the port, mission or game mode");
            check(sawMapName, "resumed host did not advertise its authored map name");
            if (std::string_view(discoveryTest) == "expire") {
                browseFor(4500, false); // The selected host stops advertising, the other stays live.
                check(!app->RootWidget()->handleButtonUp(SDL_BUTTON_LEFT, connect),
                      "expired selection still allowed Join");
            }
            if (std::string_view(discoveryTest) == "withdraw") {
                announcer.withdraw();
                browseFor(250, false);
                check(!app->RootWidget()->handleButtonUp(SDL_BUTTON_LEFT, connect),
                      "withdrawn selection still allowed Join");
                joiningObserver.emplace(true);
            }
            click(browse); // Explicitly select the resumed campaign host.
        }
        click(connect);
        if (host) std::ofstream(reopened) << port;
        while (!dynamic_cast<MultiplayerGame *>(root->GetCurrentState())) {
            render(0);
            if (!dynamic_cast<MultiplayerGame *>(root->GetCurrentState())) {
                app->RootWidget()->handleButtonDown(SDL_BUTTON_LEFT, connect);
                app->RootWidget()->handleButtonUp(SDL_BUTTON_LEFT, connect);
            }
            check(Clock::now() < timeout, "could not rehost the cooperative checkpoint");
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        render(0);
        if (joiningObserver) {
            bool hostWithdrew = false;
            while (auto packet = joiningObserver->receive())
                hostWithdrew |= packet->withdrawn && packet->endpoint.port == port;
            check(hostWithdrew, "the occupied campaign lobby stayed advertised");
        }
        check(game.cityBriefing.starts_with("Cielago Watch"), "lobby resumed the wrong mission");
        if (host) click(SPoint(size.x - 8, 43));
        else click(SPoint(size.x / 2, 43));
        while (game.policeFunding() != 75 || game.cityCaption().find("Tax 8%") == std::string::npos) {
            render(.048f);
            check(Clock::now() < timeout, "resumed players could not issue new orders");
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const auto done = portFile.string() + (host ? ".resumed-host" : ".resumed-guest");
        std::ofstream(done) << matchStateDigest(game);
        const auto other = portFile.string() + (host ? ".resumed-guest" : ".resumed-host");
        while (!std::filesystem::exists(other)) {
            check(Clock::now() < timeout, "other peer did not resume");
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        root->PopState();
        root->PopState();
    }
}

void checkLobbyPort(int menuRow) {
    auto *app = Application::Instance();
    const int x = Settings::Instance()->GetResolution().x / 2;
    auto ready = [&](MatchSession &peer, int row) {
        const auto deadline = Clock::now() + std::chrono::seconds(4);
        while (!peer.peerReady()) {
            peer.poll();
            render(.01f);
            if (peer.inLobby()) {
                app->RootWidget()->handleButtonDown(SDL_BUTTON_LEFT, {x, menuRow + row * 22});
                app->RootWidget()->handleButtonUp(SDL_BUTTON_LEFT, {x, menuRow + row * 22});
            }
            check(Clock::now() < deadline, "custom port lobby failed to connect and confirm");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    auto host = MatchSession::host(1, 0);
    const auto port = host->port();
    setLobbyPort(x, menuRow, "65536");
    click({x, menuRow + 7 * 22});
    setLobbyPort(x, menuRow, std::to_string(port));
    click({x, menuRow + 7 * 22});
    ready(*host, 7);
    host->confirmReady(matchContentDigest(host->mission(), host->gameSpeed()));
    auto enterMatch = [&] {
        const auto deadline = Clock::now() + std::chrono::seconds(5);
        while (!dynamic_cast<MultiplayerGame*>(app->RootState()->GetCurrentState())) {
            host->poll();
            render(0);
            check(Clock::now() < deadline, "guest lobby did not start the match");
        }
        render(0);
    };
    enterMatch();
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    host.reset();
    while (dynamic_cast<MultiplayerGame*>(app->RootState()->GetCurrentState())) {
        render(.05f);
        check(Clock::now() < deadline, "host quit stranded the guest");
    }
    host = MatchSession::host(2, port);
    click({x, menuRow + 7 * 22}); // Rejoin on the same address and port.
    ready(*host, 7);
    host->confirmReady(matchContentDigest(host->mission(), host->gameSpeed()));
    enterMatch();
    auto &game = *GameMan::Instance();
    click({2 * x - 8, 43}); // Reduce police funding through the rejoined guest's HUD.
    PlayerOrders orders{{OrderKind::Tax, 0, 1}};
    const auto digest = matchStateDigest(game) ^ matchContentDigest(2);
    render(.048f);
    std::optional<std::array<PlayerOrders, 2>> received;
    const auto turnDeadline = Clock::now() + std::chrono::seconds(5);
    while (!received || game.policeFunding() != 75) {
        if (!received) received = host->exchange(orders, digest);
        render(0);
        check(Clock::now() < turnDeadline, "new match failed to apply rejoined orders");
    }
    check((*received)[1].size() == 1 && (*received)[1][0].kind == OrderKind::Police &&
          game.cityCaption().find("Tax 8%") != std::string::npos, "rejoined orders went to the wrong seat");
    host.reset();
    while (dynamic_cast<MultiplayerGame*>(app->RootState()->GetCurrentState())) {
        render(.05f);
        check(Clock::now() < turnDeadline, "second host quit stranded the guest");
    }
    click({x, menuRow + 4 * 22});
    auto guest = MatchSession::join("127.0.0.1", port);
    ready(*guest, 4);
    click({x, menuRow + 9 * 22});
}

void splitScreen(bool swapped) {
    const auto first = swapped ? HOUSE_HARKONNEN : HOUSE_ATREIDES;
    const auto second = swapped ? HOUSE_ATREIDES : HOUSE_HARKONNEN;
    auto *root = Application::Instance()->RootState();
    root->PushState(multiplayerMenu());
    render(.02f);
    const auto size = Settings::Instance()->GetResolution();
    const int menuRow = std::min(size.y / 2 + 36, size.y - (10 * 22 + 55)) + 55;
    checkLobbyPort(menuRow);
    for (int step = 0; step < 2; ++step)
        click({size.x / 2, menuRow + 66}); // Select Medium.
    click({size.x / 2, menuRow + 22}); // Select versus.
    if (swapped) click({size.x / 2, menuRow + 22});
    click({size.x / 2, menuRow + 44}); // Start local split screen from the lobby.
    render(.05f);
    auto *match = dynamic_cast<MultiplayerGame *>(root->GetCurrentState());
    check(match && match->split(), "split-screen match did not open");
    check(GameMan::Instance()->cityBriefing.find("2m 0s") != std::string::npos &&
          GameMan::Instance()->GetPlayer(HOUSE_HARKONNEN).getCredits() == 5000,
          "split lobby difficulty or second human funds incorrect");
    auto event = [&](SDL_MouseID id, uint32_t type, float dx = 0, float dy = 0,
                     uint8_t button = SDL_BUTTON_LEFT, Uint64 rawTime = 0) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) {
            e.motion.which = id;
            e.motion.xrel = dx;
            e.motion.yrel = dy;
        } else if (type == SDL_EVENT_MOUSE_REMOVED)
            e.mdevice.which = id;
        else {
            e.button.which = id;
            e.button.button = button;
            e.button.clicks = rawTime ? 0 : 1;
            e.button.timestamp = rawTime;
        }
        check(SDL_PushEvent(&e), "SDL rejected a mouse event");
        Application::Instance()->HandleEvents();
    };
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(61, SDL_EVENT_MOUSE_BUTTON_DOWN);
    // Put both commanders in road placement, then cancel each using its keyboard focus.
    KeyInput road{SDLK_R, SDL_KMOD_SHIFT}, cancel{SDLK_ESCAPE, SDL_KMOD_NONE};
    auto *panel = Application::Instance()->RootWidget();
    const SPoint center{size.x / 4, size.y / 2};
    // Interleave two raw-device double clicks on different houses' units.
    auto& world = *GameMan::Instance();
    std::array<std::vector<ObjectPtr>, 2> matching;
    std::array<SPoint, 2> points;
    for (unsigned seat = 0; seat < 2; ++seat) {
        const auto view = match->viewport(seat);
        std::map<std::string, std::vector<ObjectPtr>> visible;
        for (auto group = world.getObjectsBegin(); group != world.getObjectsEnd(); ++group)
            for (const auto& [id, unit] : group->second) {
                const auto tile = unit->getPosition();
                if (unit->getOwner().getHouse() == (seat ? second : first) &&
                    unit->hasAttribute(OBJECT_UNIT) && view.contains(tile) &&
                    world.GetMap()->getCell(tile)->getObject() == unit)
                    visible[unit->getObjectName()].push_back(unit);
            }
        for (const auto& [type, units] : visible)
            if (units.size() >= 2) { matching[seat] = units; break; }
        check(!matching[seat].empty(), "expected matching units on both split maps");
        points[seat] = (matching[seat].front()->getPosition() - view.getPosition()) * BLOCKSIZE +
                       SPoint(BLOCKSIZE / 2, 56 + BLOCKSIZE / 2);
        event(seat ? 61 : 31, SDL_EVENT_MOUSE_MOTION, points[seat].x - center.x, points[seat].y - center.y);
    }
    for (unsigned press = 0; press < 2; ++press)
        for (unsigned seat = 0; seat < 2; ++seat) {
            const auto id = seat ? 61 : 31;
            const auto time = SDL_MS_TO_NS(1000 + 100 * press + 10 * seat);
            event(id, SDL_EVENT_MOUSE_BUTTON_DOWN, 0, 0, SDL_BUTTON_LEFT, time);
            event(id, SDL_EVENT_MOUSE_BUTTON_UP, 0, 0, SDL_BUTTON_LEFT, time + 1);
            check(matching[seat].front()->getStatus(STATUS_SELECTED), "raw click missed the unit");
            check(bool(matching[seat][1]->getStatus(STATUS_SELECTED)) == bool(press),
                  "double click did not select matching units for the correct seat");
        }
    for (unsigned seat = 0; seat < 2; ++seat)
        event(seat ? 61 : 31, SDL_EVENT_MOUSE_MOTION, center.x - points[seat].x, center.y - points[seat].y);
    for (unsigned seat = 0; seat < 2; ++seat) {
        const auto yard = yardOnScreen(*match, seat, seat ? second : first);
        const auto mouse = seat ? 61 : 31;
        event(mouse, SDL_EVENT_MOUSE_MOTION, yard.x - center.x, yard.y - center.y);
        event(mouse, SDL_EVENT_MOUSE_BUTTON_DOWN);
        event(mouse, SDL_EVENT_MOUSE_BUTTON_UP);
        KeyInput deploy{SDLK_D, SDL_KMOD_NONE};
        panel->handleKeyDown(&deploy);
        check(panel->handleKeyDown(&road), "commander could not start road placement");
        panel->handleKeyUp(&road);
        event(mouse, SDL_EVENT_MOUSE_MOTION, center.x - yard.x, center.y - yard.y);
    }
    panel->handleKeyDown(&cancel);
    render(0);
    check(root->GetCurrentState() == match, "second commander left match while cancelling placement");
    event(31, SDL_EVENT_MOUSE_MOTION, -center.x + 4, -center.y + 22);
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN); // Focus the first toolbar without placing a building.
    event(31, SDL_EVENT_MOUSE_BUTTON_UP);
    panel->handleKeyDown(&cancel);
    render(0);
    check(root->GetCurrentState() == match, "second commander cancelled the first commander's placement");
    event(31, SDL_EVENT_MOUSE_MOTION, center.x - 4, center.y - 22);
    event(31, SDL_EVENT_MOUSE_MOTION, 0, 43 - size.y / 2);
    event(61, SDL_EVENT_MOUSE_MOTION, size.x / 4 - 4, 43 - size.y / 2);
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(61, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(31, SDL_EVENT_MOUSE_BUTTON_UP);
    event(61, SDL_EVENT_MOUSE_BUTTON_UP);
    render(.05f);
    auto &game = *GameMan::Instance();
    {
        GameMan::PlayerView view(game, first);
        check(game.cityCaption().find("Tax 8%") != std::string::npos && game.policeFunding() == 100,
              "first mouse lost its panel");
    }
    {
        GameMan::PlayerView view(game, second);
        check(game.cityCaption().find("Tax 7%") != std::string::npos && game.policeFunding() == 75,
              "second mouse lost its panel");
    }
    event(31, SDL_EVENT_MOUSE_MOTION, size.x, -size.y);
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(31, SDL_EVENT_MOUSE_BUTTON_UP);
    render(.05f);
    const int oldSpeed = Settings::Instance()->GetGameSpeed();
    KeyInput faster{SDLK_EQUALS, SDL_KMOD_NONE};
    Application::Instance()->RootWidget()->handleKeyDown(&faster);
    render(.05f);
    check(Settings::Instance()->GetGameSpeed() == oldSpeed + 1, "split-screen speed control did not apply");
    const auto frozen = matchStateDigest(game);
    LiveGraphics::toggle();
    event(61, SDL_EVENT_MOUSE_BUTTON_DOWN); // Police control in the right pane.
    event(61, SDL_EVENT_MOUSE_BUTTON_UP);
    for (int i = 0; i < 8; ++i) render(.05f);
    check(matchStateDigest(game) == frozen, "paused split battlefield changed");
    event(61, SDL_EVENT_MOUSE_MOTION, size.x, -size.y);
    spaceEvent(SDL_EVENT_KEY_DOWN); // Resume with the right commander holding keyboard focus.
    spaceEvent(SDL_EVENT_KEY_UP);
    render(.05f);
    event(61, SDL_EVENT_MOUSE_MOTION, -4, 43);
    event(61, SDL_EVENT_MOUSE_REMOVED);
    event(62, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(62, SDL_EVENT_MOUSE_BUTTON_DOWN);
    render(.05f);
    {
        GameMan::PlayerView view(game, second);
        check(game.policeFunding() == 50, "replacement mouse did not reclaim the second seat");
    }
    const auto firstArmy = destinations(game, first);
    const auto secondArmy = destinations(game, second);
    auto selectArmy = [&](SDL_MouseID mouse) {
        // Drag across this commander's map entirely with the assigned mouse.
        event(mouse, SDL_EVENT_MOUSE_MOTION, -size.x, -size.y);
        event(mouse, SDL_EVENT_MOUSE_MOTION, 1, 57);
        event(mouse, SDL_EVENT_MOUSE_BUTTON_DOWN);
        event(mouse, SDL_EVENT_MOUSE_MOTION, size.x, size.y);
        event(mouse, SDL_EVENT_MOUSE_BUTTON_UP);
        event(mouse, SDL_EVENT_MOUSE_MOTION, -size.x / 4, -size.y / 2);
    };
    selectArmy(31);
    selectArmy(62);
    event(31, SDL_EVENT_MOUSE_MOTION, 0, 150);
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN, 0, 0, SDL_BUTTON_RIGHT);
    event(31, SDL_EVENT_MOUSE_BUTTON_UP, 0, 0, SDL_BUTTON_RIGHT);
    render(.05f);
    check(destinations(game, first) != firstArmy && destinations(game, second) == secondArmy,
          "second selection replaced the first commander's army");
    event(62, SDL_EVENT_MOUSE_MOTION, -50, 150);
    event(62, SDL_EVENT_MOUSE_BUTTON_DOWN, 0, 0, SDL_BUTTON_RIGHT);
    event(62, SDL_EVENT_MOUSE_BUTTON_UP, 0, 0, SDL_BUTTON_RIGHT);
    render(.05f);
    check(destinations(game, second) != secondArmy, "second mouse failed to move its own army");
    // Scroll each viewport from its own pointer while the other stays still.
    for (unsigned seat = 0; seat < 2; ++seat) {
        const auto own = match->viewport(seat), other = match->viewport(1 - seat);
        const int direction = own.x ? -1 : 1;
        const auto id = seat ? 62 : 31;
        event(id, SDL_EVENT_MOUSE_MOTION, direction * size.x, 0);
        render(.08f);
        check(match->viewport(seat).x != own.x && match->viewport(1 - seat) == other,
              "edge scrolling moved the wrong viewport");
        event(id, SDL_EVENT_MOUSE_MOTION, -direction * size.x / 4, 0);
    }
    for (unsigned seat = 0; seat < 2; ++seat) {
        const auto own = match->viewport(seat), other = match->viewport(1 - seat);
        const auto id = seat ? 62 : 31;
        const int direction = own.x ? 1 : -1;
        event(id, SDL_EVENT_MOUSE_BUTTON_DOWN, 0, 0, SDL_BUTTON_MIDDLE);
        event(id, SDL_EVENT_MOUSE_MOTION, direction * BLOCKSIZE / 2, 0);
        event(id, SDL_EVENT_MOUSE_MOTION, direction * BLOCKSIZE / 2, 0);
        check(match->viewport(seat).x == own.x - direction && match->viewport(1 - seat) == other,
              "middle drag failed to pan just the assigned viewport");
        event(id, SDL_EVENT_MOUSE_BUTTON_UP, 0, 0, SDL_BUTTON_MIDDLE);
        event(id, SDL_EVENT_MOUSE_MOTION, -direction * BLOCKSIZE, 0);
        check(match->viewport(seat).x == own.x - direction, "camera kept dragging after release");
    }
    // Transfer keyboard focus while an arrow is held. The old camera must stop.
    const auto held = match->viewport(1).x ? SDLK_LEFT : SDLK_RIGHT;
    KeyInput arrow{held, SDL_KMOD_NONE};
    Application::Instance()->RootWidget()->handleKeyDown(&arrow);
    render(.08f);
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(31, SDL_EVENT_MOUSE_BUTTON_UP);
    Application::Instance()->RootWidget()->handleKeyUp(&arrow);
    const auto stopped = match->viewport(1);
    render(.08f);
    check(match->viewport(1) == stopped, "inactive camera retained a held arrow");
    auto checkKeyboardSeat = [&](unsigned seat) {
        const auto own = match->viewport(seat), other = match->viewport(1 - seat);
        KeyInput key{own.x ? SDLK_LEFT : SDLK_RIGHT, SDL_KMOD_NONE};
        Application::Instance()->RootWidget()->handleKeyDown(&key);
        render(.08f);
        Application::Instance()->RootWidget()->handleKeyUp(&key);
        check(match->viewport(seat).x != own.x && match->viewport(1 - seat) == other,
              "keyboard input went to the wrong commander");
    };
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(62, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(62, SDL_EVENT_MOUSE_BUTTON_UP);
    event(31, SDL_EVENT_MOUSE_BUTTON_UP);
    checkKeyboardSeat(1);
    event(62, SDL_EVENT_MOUSE_REMOVED);
    checkKeyboardSeat(0);
    event(63, SDL_EVENT_MOUSE_BUTTON_DOWN);
    checkKeyboardSeat(1);
    for (int i = 0; i < 12; ++i)
        Application::Instance()->RootWidget()->handleKeyDown(&faster);
    render(.05f);
    check(Settings::Instance()->GetGameSpeed() == 10, "split-screen speed exceeded its upper limit");
    KeyInput slower{SDLK_KP_MINUS, SDL_KMOD_NONE};
    for (int i = 0; i < 12; ++i)
        Application::Instance()->RootWidget()->handleKeyDown(&slower);
    render(.05f);
    check(Settings::Instance()->GetGameSpeed() == 1, "split-screen speed exceeded its lower limit");
    const auto left = match->viewport(0);
    const auto factory = selectFactory(*match, 1, second);
    check(match->viewport(0) == left, "selecting a factory moved the other player's camera");
    event(63, SDL_EVENT_MOUSE_MOTION, size.x, -size.y);
    event(63, SDL_EVENT_MOUSE_MOTION, -8, 22);
    event(63, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(63, SDL_EVENT_MOUSE_BUTTON_UP);
    render(.05f);
    check(factory->isProducingUnit(), "second commander's production click missed the selected factory");
    root->PopState();
    check(Settings::Instance()->GetGameSpeed() == oldSpeed, "split-screen speed leaked into local settings");
    root->PushState(new MultiplayerGame(9));
    render(.05f);
    match = dynamic_cast<MultiplayerGame*>(root->GetCurrentState());
    check(match && game.cityBriefing.starts_with("Carthag Vise"), "cooperative campaign did not load");
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(62, SDL_EVENT_MOUSE_BUTTON_DOWN);
    auto win = [&] {
        for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
            for (const auto& [id, object] : group->second)
                if (object->hasAttribute(OBJECT_STRUCTURE) && object->getOwner() != game.LocalPlayer())
                    object->destroy();
        game.Update(120);
        render(.05f);
        check(game.cityMissionOutcome() == SkirmishOutcome::Victory, "cooperative mission did not finish");
    };
    win();
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN);
    render(.05f);
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN);
    render(.05f);
    check(game.cityBriefing.starts_with("Carthag Vise"), "one seat advanced the campaign twice");
    event(62, SDL_EVENT_MOUSE_BUTTON_DOWN);
    render(.05f);
    render(.05f);
    check(game.cityBriefing.starts_with("All Against Atreides"), "both seats failed to advance the campaign");
    check(loadCityProgress(CityCampaignSlot::Cooperative).mission == 10, "split campaign progress lost");
    win();
    event(31, SDL_EVENT_MOUSE_BUTTON_DOWN);
    event(62, SDL_EVENT_MOUSE_BUTTON_DOWN);
    render(.05f);
    check(std::string(root->GetCurrentState()->GetName())=="MultiplayerLobby", "final mission did not return to lobby");
    check(loadCityProgress(CityCampaignSlot::Cooperative).mission == 1, "completed campaign did not reset");
    root->PopState();
}
} // namespace
int main(int argc, char **argv) try {
    Application::Instance()->Init();
    // A failed assertion must not leave a renderer holding the test output pipe open.
    struct RendererGuard {
        ~RendererGuard() { LiveGraphics::shutdown(); }
    } rendererGuard;
    if (argc == 2 && (std::string_view(argv[1]) == "split" || std::string_view(argv[1]) == "split-swapped"))
        splitScreen(std::string_view(argv[1]) == "split-swapped");
    else if (argc == 4)
        network(argv[1], argv[2], argv[3]);
    else
        throw std::invalid_argument("invalid test arguments");
    Application::Destroy();
    Settings::Destroy();
    return 0;
} catch (const eastwood::Exception &e) {
    std::cerr << e.getMessage() << '\n';
    return 1;
} catch (const boost::python::error_already_set &) {
    PyErr_Print();
    return 1;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
