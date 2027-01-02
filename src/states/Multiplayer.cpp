#include "states/Multiplayer.h"
#include "Application.h"
#include "CampaignCheckpoint.h"
#include "GameMan.h"
#include "Network/MatchOrders.h"
#include "Network/LanDiscovery.h"
#include "SplitMice.h"
#include "ResMan.h"
#include <eastwood/IniFile.h>
#include "Settings.h"
#include "gui2/Button.h"
#include "gui2/Container.h"
#include "gui2/Frame.h"
#include "gui2/Label.h"
#include "gui2/MapWidget.h"
#include "gui2/VBox.h"
#include "objects/BuilderClass.h"
#include "states/MainMenuBase.h"
#include "mmath.h"
#include <algorithm>
#include <cmath>
#include <charconv>
#include <functional>
#include <string_view>
#include <utility>

namespace {
constexpr int toolbarHeight = 56;
constexpr int pauseWidth = 52;

class ConnectionField final : public BoringButton {
  public:
    ConnectionField(std::string label, std::string initial, bool numeric = false)
        : BoringButton(label + ": " + initial), value(std::move(initial)), label(std::move(label)), numeric(numeric) {
        onClick.connect([this] {
            editing = !editing;
            fresh = editing;
            refresh();
        });
    }
    bool handleKeyDown(KeyInput *key) override {
        if (!editing || !enabled())
            return false;
        if (key->sym == SDLK_RETURN || key->sym == SDLK_ESCAPE)
            editing = false;
        else if (key->sym == SDLK_BACKSPACE) {
            if (fresh)
                value.clear();
            else if (!value.empty())
                value.pop_back();
            fresh = false;
        } else if (key->sym == SDLK_V && (key->mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
            char *clipboard = SDL_GetClipboardText();
            if (clipboard) {
                std::string_view text(clipboard);
                const auto first = text.find_first_not_of(" \t\r\n");
                if (first != text.npos)
                    insert(text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1));
                SDL_free(clipboard);
            }
        } else {
            const auto c = key->sym;
            if (c > 127 || !accepts(static_cast<char>(c)))
                return false;
            const char typed = static_cast<char>(c);
            insert(std::string_view(&typed, 1));
        }
        refresh();
        return true;
    }
    std::string value;
    void finishEditing() {
        editing = false;
        refresh();
    }

  private:
    std::string label;
    bool numeric;
    bool editing = false, fresh = false;
    bool accepts(char c) const {
        return (c >= '0' && c <= '9') || (!numeric && (c == '.' || c == '-' ||
               (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')));
    }
    void insert(std::string_view text) {
        const auto used = fresh ? 0 : value.size();
        if (text.size() > 253 - used || !std::all_of(text.begin(), text.end(), [this](char c) { return accepts(c); }))
            return;
        if (fresh) value.clear();
        value.append(text);
        fresh = false;
    }
    void refresh() {
        setCaption((editing ? "> " : label + ": ") +
                   value.substr(value.size() > 19 ? value.size() - 19 : 0));
    }
};

class Lobby final : public MainMenuBaseState {
  public:
    Lobby() {
        auto add = [this](BoringButton *b) {
            b->setSize(SPoint(bw, bh));
            m_vbox->addChild(b);
            return b;
        };
        map = add(new BoringButton("City mission 1"));
        map->onClick.connect([this] {
            if (!session) {
                mission = mission % 10 + 1;
                map->setCaption("City mission " + std::to_string(mission));
            }
        });
        mode = add(new BoringButton("Mode: shared house"));
        mode->onClick.connect([this] {
            if (!session) {
                switch (houses) {
                case MatchHouses::Shared: houses = MatchHouses::AtreidesFirst; break;
                case MatchHouses::AtreidesFirst: houses = MatchHouses::HarkonnenFirst; break;
                case MatchHouses::HarkonnenFirst: houses = MatchHouses::Shared; break;
                }
                showHouses();
            }
        });
        local = add(new BoringButton("Split screen - two mice"));
        local->onClick.connect([this] {
            if (!session) {
                restoreCoop = houses == MatchHouses::Shared;
                mp_parent->PushState(new MultiplayerGame(mission, {}, houses, difficulty));
            }
        });
        level = add(new BoringButton(""));
        level->onClick.connect([this] {
            difficulty = static_cast<CityDifficulty>((static_cast<size_t>(difficulty) + 1) % cityDifficultyNames.size());
            showDifficulty(difficulty);
        });
        host = add(new BoringButton("Host network game"));
        host->onClick.connect([this] { connect(true); });
        address = new ConnectionField("Host", "localhost");
        add(address);
        port = new ConnectionField("UDP port", std::to_string(MatchSession::defaultPort), true);
        add(port);
        address->onClick.connect([this] { port->finishEditing(); cancelSearch(); });
        port->onClick.connect([this] { address->finishEditing(); cancelSearch(); });
        join = add(new BoringButton("Join network game"));
        join->onClick.connect([this] { connect(false); });
        findLan = add(new BoringButton("Find LAN game"));
        findLan->onClick.connect([this] {
            if (discovery) {
                if (lanGames.empty()) {
                    discovery->requestGames();
                    return;
                }
                auto current = selectedHost();
                if (current == lanGames.end() || ++current == lanGames.end())
                    current = lanGames.begin();
                selectHost(current->endpoint);
                refreshSearch();
                return;
            }
            discovery.emplace(true);
            if (!discovery->available()) {
                discovery.reset();
                findLan->setCaption("LAN search unavailable");
                return;
            }
            address->finishEditing();
            port->finishEditing();
            join->setEnabled(false);
            discovery->requestGames();
            findLan->setCaption("Searching LAN...");
        });
        auto *back = add(new BoringButton("Back"));
        back->onClick.connect([this] {
            if (session) {
                session.reset();
                restore();
            } else
                PopState();
        });
    }
    const char *GetName() override { return "MultiplayerLobby"; }
    int Execute(float dt) override {
        const int result = MainMenuBaseState::Execute(dt);
        if (discovery && !session)
            pollSearch();
        if (session) {
            session->poll();
            if (discovery && session->isHost() && !session->inLobby() &&
                !session->started() && session->error().empty())
                discovery->announce(session->port(), advertisedMap);
            else if (discovery)
                discovery->withdraw();
            if (!session->error().empty()) {
                const auto reason = session->error();
                session.reset();
                restore();
                status->setCaption(reason);
            } else if (session->inLobby()) {
                if (!showingSetup) {
                    map->setCaption("City mission " + std::to_string(session->mission()) +
                                    " - speed " + std::to_string(session->gameSpeed()));
                    const auto house = commanderHouse(session->houses(), session->isHost() ? 0 : 1);
                    if (session->duel())
                        mode->setCaption(house == HOUSE_ATREIDES ? "House: Atreides" : "House: Harkonnen");
                    else
                        mode->setCaption("Shared Atreides");
                    showDifficulty(session->difficulty());
                    showingSetup = true;
                }
                const std::string label = session->localReady() ? "Waiting for peer..." :
                                          session->peerReady() ? "Peer ready - confirm" : "Confirm ready";
                if (label != readyLabel) {
                    readyLabel = label;
                    status->setCaption(label);
                    status->setEnabled(!session->localReady());
                }
            } else if (session->started()) {
                restoreCoop = session->isHost() && !session->duel();
                int selected = session->mission();
                discovery.reset();
                auto* game = new MultiplayerGame(selected, std::move(session));
                game->onConnectionLost = [this](const std::string& reason) { lastMatchError = reason; };
                mp_parent->PushState(game);
            } else if (showingSetup) {
                showingSetup = false;
                readyLabel.clear();
                status->setCaption(session->rejectedContent() ? "Content mismatch - waiting" : "Waiting for player...");
                status->setEnabled(false);
            }
        }
        return result;
    }
    void JustMadeActive() override {
        MainMenuBaseState::JustMadeActive();
        if (restoreCoop) {
            const auto progress = loadCityProgress(CityCampaignSlot::Cooperative);
            mission = progress.mission;
            difficulty = progress.difficulty;
            restoreCoop = false;
        }
        restore();
        if (!lastMatchError.empty()) {
            join->setCaption(std::exchange(lastMatchError, {}));
        }
    }

  private:
    void resize() override {
        MainMenuBaseState::resize();
        const int bottom = Settings::Instance()->GetResolution().y - m_menuFrame->h;
        m_menuFrame->y = std::clamp(m_menuFrame->y, 0, std::max(0, bottom));
    }
    void showHouses() {
        switch (houses) {
        case MatchHouses::Shared: mode->setCaption("Mode: shared house"); break;
        case MatchHouses::AtreidesFirst: mode->setCaption("Versus: P1 Atreides"); break;
        case MatchHouses::HarkonnenFirst: mode->setCaption("Versus: P1 Harkonnen"); break;
        }
    }
    void showDifficulty(CityDifficulty selected) {
        level->setCaption(std::string("Difficulty: ") + cityDifficultyName(selected));
    }
    struct LanGame {
        LanDiscovery::Endpoint endpoint;
        LanDiscovery::Clock::time_point lastSeen;
        std::optional<LanDiscovery::Details> details;
        LanDiscovery::Clock::time_point detailsSeen;
    };
    std::vector<LanGame>::iterator selectedHost() {
        return std::find_if(lanGames.begin(), lanGames.end(), [this](const LanGame& game) {
            return selectedLan == game.endpoint;
        });
    }
    void selectHost(const LanDiscovery::Endpoint& endpoint) {
        selectedLan = endpoint;
        address->value = endpoint.address;
        port->value = std::to_string(endpoint.port);
        address->finishEditing();
        port->finishEditing();
    }
    void refreshSearch() {
        const auto current = selectedHost();
        join->setEnabled(current != lanGames.end());
        std::string caption;
        if (lanGames.empty())
            caption = selectedLan ? "Host left - searching" : "Searching LAN...";
        else if (current == lanGames.end())
            caption = "Host left - choose next";
        else if (current->details) {
            caption = "M" + std::to_string(current->details->mission) +
                      (current->details->duel ? " Versus" : " Co-op");
            if (lanGames.size() > 1)
                caption += "  " + std::to_string(current - lanGames.begin() + 1) + "/" +
                           std::to_string(lanGames.size()) + " >";
        } else if (lanGames.size() == 1)
            caption = "Found - click Join";
        else
            caption = "LAN " + std::to_string(current - lanGames.begin() + 1) + "/" +
                      std::to_string(lanGames.size()) + " - next";
        std::string joinCaption = "Join network game";
        if (current != lanGames.end() && current->details && !current->details->mapName.empty())
            joinCaption = "Join: " + current->details->mapName.substr(0, 20);
        if (join->getCaption() != joinCaption) join->setCaption(joinCaption);
        if (findLan->getCaption() != caption)
            findLan->setCaption(caption);
    }
    void pollSearch() {
        const auto now = LanDiscovery::Clock::now();
        constexpr auto lifetime = std::chrono::seconds(4);
        bool changed = std::erase_if(lanGames, [&](const LanGame& game) { return now - game.lastSeen >= lifetime; }) != 0;
        if (auto found = discovery->receive()) {
            auto entry = std::find_if(lanGames.begin(), lanGames.end(),
                [&](const LanGame& game) { return game.endpoint == found->endpoint; });
            if (found->withdrawn) {
                if (entry != lanGames.end()) {
                    lanGames.erase(entry);
                    changed = true;
                }
            } else {
                if (entry == lanGames.end() && lanGames.size() < 64) {
                    lanGames.push_back({found->endpoint, now, {}, {}});
                    entry = std::prev(lanGames.end());
                    changed = true;
                }
                if (entry != lanGames.end()) {
                    entry->lastSeen = now;
                    // A host also sends the shorter listings understood by earlier clients.
                    const bool expired = now - entry->detailsSeen >= lifetime;
                    const bool keepName = entry->details && !entry->details->mapName.empty() &&
                        found->details && found->details->mapName.empty() &&
                        entry->details->mission == found->details->mission && entry->details->duel == found->details->duel;
                    if ((found->details && !keepName) || (entry->details && expired)) {
                        changed |= entry->details != found->details;
                        entry->details = found->details;
                        entry->detailsSeen = now;
                    }
                    if (!selectedLan)
                        selectHost(entry->endpoint);
                }
            }
        }
        if (changed) {
            refreshSearch();
        }
    }
    void cancelSearch() {
        if (session || !discovery) return;
        discovery.reset();
        lanGames.clear();
        selectedLan.reset();
        join->setEnabled(true);
        join->setCaption("Join network game");
        findLan->setCaption("Find LAN game");
    }
    void restore() {
        discovery.reset();
        lanGames.clear();
        selectedLan.reset();
        findLan->setCaption("Find LAN game");
        showDifficulty(difficulty);
        showingSetup = false;
        readyLabel.clear();
        map->setCaption("City mission " + std::to_string(mission));
        showHouses();
        host->setCaption("Host network game");
        join->setCaption("Join network game");
        for (auto *b : {host, join, map, mode, local, level, findLan, static_cast<BoringButton *>(address), static_cast<BoringButton *>(port)})
            b->setEnabled(true);
    }
    void connect(bool server) {
        if (session) {
            if (showingSetup && session->inLobby() && !session->localReady() && server == session->isHost()) {
                try {
                    session->confirmReady(matchContentDigest(session->mission(), session->gameSpeed()));
                } catch (const std::exception &) {
                    status->setCaption("Cannot read match content");
                }
            }
            return;
        }
        restore();
        status = server ? host : join;
        try {
            address->finishEditing();
            port->finishEditing();
            uint16_t selectedPort = 0;
            const auto &text = port->value;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), selectedPort);
            if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || !selectedPort)
                throw std::invalid_argument("Port must be 1-65535");
            session = server ? MatchSession::host(mission, selectedPort, houses, difficulty,
                                                  Settings::Instance()->GetGameSpeed())
                             : MatchSession::join(address->value, selectedPort);
            if (server) {
                advertisedMap = {mission, session->duel()};
                try {
                    eastwood::IniFile scenario(ResMan::Instance()->getFile(cityCampaignPath(mission)));
                    advertisedMap.mapName = scenario.getStringValue("BRIEFING", "Name");
                } catch (const std::runtime_error&) {
                    // The lobby can still advertise the mission number without the briefing.
                }
                discovery.emplace(false);
            }
            status->setCaption(server ? "Waiting for player..." : "Connecting...");
            for (auto *b : {host, join, map, mode, local, level, findLan, static_cast<BoringButton *>(address), static_cast<BoringButton *>(port)})
                b->setEnabled(false);
        } catch (const std::exception &e) {
            status->setCaption(e.what());
        }
    }
    CityDifficulty difficulty = CityDifficulty::Easiest;
    int mission = 1;
    bool restoreCoop = true;
    bool showingSetup = false;
    std::string readyLabel, lastMatchError;
    MatchHouses houses = MatchHouses::Shared;
    BoringButton *level, *map, *mode, *local, *host, *join, *status = nullptr;
    BoringButton *findLan;
    LanDiscovery::Details advertisedMap{};
    std::optional<LanDiscovery> discovery;
    std::vector<LanGame> lanGames;
    std::optional<LanDiscovery::Endpoint> selectedLan;
    ConnectionField *address, *port;
    std::unique_ptr<MatchSession> session;
};

struct Commander {
    HOUSETYPE house = HOUSE_ATREIDES;
    MapWidget map;
    std::function<bool()> acknowledge;
    std::function<void()> requestPause;
    Label pauseLabel{"Pause"}, resumeLabel{"Resume"};
    Label heading, action, city;
    Label next{"Next"}, lower{"Tax -"}, raise{"Tax +"};
    std::string headingText, actionText, cityText;
    std::optional<SDL_MouseID> mouse;
    float x = 0, y = 0;
    Uint64 lastPress = 0;
    SPoint lastPressPoint;
    uint8_t pressCount = 1;
    uint8_t clicks(const SDL_MouseButtonEvent& event, bool down) {
        if (event.clicks || event.button != SDL_BUTTON_LEFT)
            return event.clicks;
        if (down) {
            const auto p = point();
            const bool twice = lastPress && event.timestamp - lastPress < SDL_MS_TO_NS(500) &&
                std::abs(p.x - lastPressPoint.x) <= 4 && std::abs(p.y - lastPressPoint.y) <= 4;
            pressCount = twice ? 2 : 1;
            lastPress = twice ? 0 : event.timestamp;
            lastPressPoint = p;
        }
        return pressCount;
    }
    size_t design = 0;
    std::unique_ptr<Image> surface;
    static void label(Label &l, std::string &old, std::string text) {
        if (old != text) {
            old = std::move(text);
            l.setLabel(old);
        }
    }
    void resize(int w, int h) {
        if (surface && surface->getSize() == UPoint(w, h))
            return;
        surface = std::make_unique<Image>(UPoint(w, h));
        map.setSize(UPoint(w, std::max(1, h - toolbarHeight)));
        map.setPosition(SPoint(0, toolbarHeight));
        map.updateCamera(0);
        x = w / 2;
        y = h / 2;
    }
    SPoint point() const { return SPoint(static_cast<int>(x), static_cast<int>(y)); }
    void click(uint8_t button, SPoint point, bool down, uint8_t clicks) {
        GameMan::PlayerView view(*GameMan::Instance(), house);
        if (down && button == SDL_BUTTON_LEFT && acknowledge())
            return;
        if (!down) {
            map.handleButtonUp(button, point, clicks);
            return;
        }
        if (button == SDL_BUTTON_LEFT && point.y < 16 && point.x >= map.w - pauseWidth) {
            requestPause();
            return;
        }
        if (point.y >= toolbarHeight) {
            map.handleButtonDown(button, point);
            return;
        }
        if (button != SDL_BUTTON_LEFT || point.y < 16)
            return;
        const auto builder = map.getSelectedBuilder();
        if (point.y >= 36) {
            const int third = std::max(1, map.w / 3);
            if (point.x < third)
                map.sendOrder({OrderKind::Tax, 0, -1});
            else if (point.x < third * 2)
                map.sendOrder({OrderKind::Tax, 0, 1});
            else
                map.sendOrder({OrderKind::Police, 0, GameMan::Instance()->policeFunding() == 0 ? 100 : -25});
        } else if (point.x < map.w / 3) {
            ++design;
        } else if (builder) {
            const auto &plans = builder->constructionOptions();
            if (!plans.empty())
                map.beginBuildingPlacement(builder->getObjectID(), design % plans.size());
            else if (!builder->unitOptions().empty())
                map.sendOrder({OrderKind::Produce, builder->getObjectID(), 0, 0,
                               static_cast<uint32_t>(design % builder->unitOptions().size())});
        } else {
            KeyInput deploy{SDLK_D, SDL_KMOD_NONE};
            if (!map.handleKeyDown(&deploy))
                map.cycleFormation();
        }
    }
    void draw(bool split, int slot, int mission, const std::string &status, bool finished, bool paused, Image &target, SPoint offset) {
        GameMan::PlayerView view(*GameMan::Instance(), house);
        surface->fillRect(0);
        map.draw(*surface, {});
        auto &game = *GameMan::Instance();
        std::string caption = status;
        if (caption.empty() && split && !mouse)
            caption = "Click mouse for P" + std::to_string(slot + 1);
        if (caption.empty())
            caption = std::string(house == HOUSE_ATREIDES ? "Atreides" : "Harkonnen") + "   M" +
                      std::to_string(mission) + "   " + std::to_string(game.LocalPlayer().getCredits()) +
                      " cr";
        if (status.empty() || paused)
            caption += "   Speed " + std::to_string(Settings::Instance()->GetGameSpeed());
        label(heading, headingText, std::move(caption));
        std::string choice = "Deploy / formation";
        if (auto b = map.getSelectedBuilder()) {
            if (!b->constructionOptions().empty())
                choice = b->constructionOptions()[design % b->constructionOptions().size()].structure;
            else if (!b->unitOptions().empty())
                choice = b->unitOptions()[design % b->unitOptions().size()].unit;
        }
        label(action, actionText, choice);
        label(city, cityText, "Police " + std::to_string(game.policeFunding()) + "%");
        heading.draw(*surface, {2, 1});
        if (!finished)
            (paused ? resumeLabel : pauseLabel).draw(*surface, SPoint(map.w - pauseWidth, 1));
        next.draw(*surface, {2, 18});
        action.draw(*surface, SPoint(map.w / 3 + 2, 18));
        lower.draw(*surface, {2, 38});
        raise.draw(*surface, SPoint(map.w / 3 + 2, 38));
        city.draw(*surface, SPoint(2 * map.w / 3 + 2, 38));
        if (split) {
            const auto p = point();
            const int colour = slot ? 231 : 15;
            surface->drawHLine(UPoint(std::max(0, p.x - 4), p.y), std::min<int>(map.w - 1, p.x + 4), colour);
            surface->drawVLine(UPoint(p.x, std::max(0, p.y - 4)),
                               std::min<int>(surface->getSize().y - 1, p.y + 4), colour);
        }
        target.blitFrom(*surface, offset);
    }
};
} // namespace

State *multiplayerMenu() { return new Lobby(); }

struct MultiplayerGame::Match final : Widget {
    explicit Match(int m, std::unique_ptr<MatchSession> s, MatchHouses setup, CityDifficulty selected)
        : mission(m), network(std::move(s)), houses(network ? network->houses() : setup), duel(houses != MatchHouses::Shared),
          difficulty(network ? network->difficulty() : selected),
          speed(network ? network->gameSpeed() : Settings::Instance()->GetGameSpeed()) {
        seats[0].house = commanderHouse(houses, network && !network->isHost() ? 1 : 0);
        seats[1].house = commanderHouse(houses, 1);
        for (size_t i = 0; i < seats.size(); ++i) {
            seats[i].requestPause = [this, i] {
                if (!finished() && status.empty() && pending[i].size() < MatchSession::maxOrders * 8)
                    pending[i].push_back({OrderKind::MatchPause, 0, 0, 0, pauseRevision});
            };
            seats[i].map.sendOrder = [this, i](const PlayerOrder &order) {
                if (!status.empty() || finished() || paused() || pending[i].size() >= MatchSession::maxOrders * 8)
                    return false;
                pending[i].push_back(order);
                return true;
            };
            seats[i].acknowledge = [this, i] {
                if (!finished())
                    return false;
                if (pending[i].empty())
                    pending[i].push_back({OrderKind::Ready});
                return true;
            };
        }
    }
    int mission;
    std::unique_ptr<MatchSession> network;
    std::array<Commander, 2> seats;
    MatchHouses houses;
    bool duel;
    CityDifficulty difficulty;
    int speed;
    SplitMice mice;
    std::array<PlayerOrders, 2> pending;
    std::string status, resultText;
    SkirmishOutcome outcome = SkirmishOutcome::Ongoing;
    std::array<bool, 2> ready{};
    uint32_t round = 0;
    // Each change consumes one revision, so simultaneous clicks only change state once.
    uint32_t pauseRevision = 0;
    size_t pausedBy = 0;
    bool paused() const { return pauseRevision % 2 != 0; }
    bool finished() const { return outcome != SkirmishOutcome::Ongoing; }
    float accumulated = 0;
    uint64_t content = 0;
    bool loaded = false, quit = false;
    unsigned keyboardSeat = 0;
    bool split() const { return !network; }
    bool ownsCoopProgress() const { return !duel && (split() || network->isHost()); }
    void layout() {
        const auto size = Settings::Instance()->GetResolution();
        if (getSize() == size && seats[0].surface)
            return;
        setSize(size);
        const int half = split() ? size.x / 2 : size.x;
        seats[0].resize(std::max(1, half), std::max(1, int(size.y)));
        if (split())
            seats[1].resize(std::max(1, int(size.x) - half), std::max(1, int(size.y)));
    }
    void draw(Image &screen, SPoint off) override {
        if (!loaded)
            return;
        layout();
        std::string message = status.empty() ? resultText : status;
        if (status.empty() && finished())
            message += network && network->continuingAlone() ? " - click to continue" : " - both click to continue";
        if (status.empty() && network && network->reconnecting())
            message = "Reconnecting to match...";
        if (message.empty() && paused())
            message = split() ? (pausedBy == 0 ? "Paused by P1" : "Paused by P2")
                              : (pausedBy == 0 ? "Paused by host" : "Paused by guest");
        if (message.empty() && network && network->continuingAlone())
            message = "Guest left - " + std::to_string(GameMan::Instance()->LocalPlayer().getCredits()) + " cr";
        if (message.empty() && network && network->waitingForPeer())
            message = "Waiting for other player...";
        seats[0].draw(split(), 0, mission, message, finished(), paused(), screen, off);
        if (split())
            seats[1].draw(true, 1, mission, message, finished(), paused(), screen, off + SPoint(w / 2, 0));
    }
    bool handleMotion(SPoint p) override {
        if (!split() && loaded) {
            GameMan::PlayerView v(*GameMan::Instance(), seats[0].house);
            seats[0].map.handleMotion(p);
        }
        return true;
    }
    bool handleButtonDown(uint8_t b, SPoint p) override {
        if (!split() && loaded)
            seats[0].click(b, p, true, 1);
        return true;
    }
    bool handleButtonUp(uint8_t b, SPoint p, uint8_t c) override {
        if (!split() && loaded)
            seats[0].click(b, p, false, c);
        return true;
    }
    bool handleKeyDown(KeyInput *key) override {
        if (key->sym == SDLK_ESCAPE) {
            auto &map = seats[keyboardSeat].map;
            if (loaded && map.isPlacingBuilding())
                return map.handleKeyDown(key);
            quit = true;
            return true;
        }
        if (!loaded)
            return false;
        if (key->sym == SDLK_F5 && network && !network->isHost()) {
            network->reconnect();
            return true;
        }
        if (key->sym == SDLK_PLUS || key->sym == SDLK_EQUALS || key->sym == SDLK_KP_PLUS ||
            key->sym == SDLK_MINUS || key->sym == SDLK_KP_MINUS) {
            auto &orders = pending[keyboardSeat];
            if ((split() || network->isHost()) && !finished() && status.empty() && orders.size() < MatchSession::maxOrders * 8) {
                const int delta = key->sym == SDLK_MINUS || key->sym == SDLK_KP_MINUS ? -1 : 1;
                orders.push_back({OrderKind::MatchSpeed, 0, delta});
            }
            return true;
        }
        if (key->sym == SDLK_SPACE || key->sym == SDLK_PAUSE || key->sym == SDLK_F6) {
            seats[keyboardSeat].requestPause();
            return true;
        }
        GameMan::PlayerView view(*GameMan::Instance(), seats[keyboardSeat].house);
        return seats[keyboardSeat].map.handleKeyDown(key);
    }
    bool handleKeyUp(KeyInput *key) override { return loaded && seats[keyboardSeat].map.handleKeyUp(key); }
    void focusKeyboard(Commander &seat) {
        const unsigned slot = static_cast<unsigned>(&seat - seats.data());
        if (keyboardSeat != slot) {
            seats[keyboardSeat].map.releaseKeyboard();
            keyboardSeat = slot;
        }
    }
    void cancelInput() override {
        if (split())
            mice.poll(false, [&](const SDL_Event &e) { device(e, 1, 1); });
        for (auto &s : seats)
            s.map.cancelInput();
    }
    bool device(const SDL_Event &e, float sx, float sy) {
        if (!split() || !loaded)
            return false;
        SDL_MouseID id;
        switch (e.type) {
        case SDL_EVENT_MOUSE_MOTION:
            id = e.motion.which;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            id = e.button.which;
            break;
        case SDL_EVENT_MOUSE_REMOVED:
            id = e.mdevice.which;
            break;
        default:
            return false;
        }
        if (id == SDL_TOUCH_MOUSEID || id == SDL_PEN_MOUSEID)
            return true;
        auto it =
            std::find_if(seats.begin(), seats.end(), [id](const Commander &s) { return s.mouse == id; });
        if (it == seats.end()) {
            if (e.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
                return true;
            it = std::find_if(seats.begin(), seats.end(), [](const Commander &s) { return !s.mouse; });
            if (it != seats.end()) {
                it->lastPress = 0;
                it->mouse = id;
                focusKeyboard(*it);
            }
            return true;
        }
        if (e.type == SDL_EVENT_MOUSE_REMOVED) {
            it->mouse.reset();
            it->map.cancelInput();
            if (&*it == &seats[keyboardSeat] && seats[1 - keyboardSeat].mouse)
                focusKeyboard(seats[1 - keyboardSeat]);
        } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
            it->x = std::clamp(it->x + e.motion.xrel * sx, 0.f, float(it->map.w - 1));
            it->y = std::clamp(it->y + e.motion.yrel * sy, 0.f, float(h - 1));
            GameMan::PlayerView view(*GameMan::Instance(), it->house);
            it->map.handleMotion(it->point());
        } else {
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                focusKeyboard(*it);
            const bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            it->click(e.button.button, it->point(), down, it->clicks(e.button, down));
        }
        return true;
    }
};

MultiplayerGame::MultiplayerGame(int mission, std::unique_ptr<MatchSession> session, MatchHouses houses, CityDifficulty difficulty)
    : match(std::make_unique<Match>(mission, std::move(session), houses, difficulty)) {}
MultiplayerGame::~MultiplayerGame() = default;
bool MultiplayerGame::split() const { return match->split(); }
Rect MultiplayerGame::viewport(unsigned seat) const { return match->seats.at(seat).map.visibleTiles(); }
bool MultiplayerGame::mouseEvent(const SDL_Event &e, float sx, float sy) {
    return match->mice.active()
               ? (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                  e.type == SDL_EVENT_MOUSE_BUTTON_UP || e.type == SDL_EVENT_MOUSE_REMOVED)
               : match->device(e, sx, sy);
}
void MultiplayerGame::JustMadeActive() {
    State::JustMadeActive();
    Settings::Instance()->setNetworkGameSpeed(match->speed);
    Application::Instance()->RootWidget()->addChild(match.get());
    if (split())
        Application::Instance()->setSplitMouseRouter([this](const SDL_Event& event, float sx, float sy) {
            return mouseEvent(event, sx, sy);
        });
}
void MultiplayerGame::JustMadeInactive() {
    if (split())
        Application::Instance()->setSplitMouseRouter({});
    Application::Instance()->RootWidget()->deleteChild(match.get());
    GameMan::Instance()->Clear();
    Settings::Instance()->setNetworkGameSpeed(std::nullopt);
    State::JustMadeInactive();
}
int MultiplayerGame::Execute(float dt) {
    auto &m = *match;
    if (m.quit)
        return -1;
    auto &game = *GameMan::Instance();
    if (!m.loaded) {
        game.Init(); // Prior matches may have allocated different object IDs on each peer.
        randomEngine.seed((m.network ? m.network->seed() : 1u) + m.round);
        if (!game.LoadScenario(cityCampaignPath(m.mission), HOUSE_ATREIDES, true, 0, true,
                               m.difficulty, m.duel))
            return -1;
        if (m.network)
            m.content = matchContentDigest(m.mission);
        m.layout();
        for (auto &seat : m.seats) {
            auto centre = game.getTacticalPos();
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto &[id, object] : group->second)
                    if (object->getOwner().getHouse() == seat.house &&
                        object->getObjectName() == "Const Yard")
                        centre = object->getPosition();
            seat.map.resetScenario(centre);
            seat.map.centerMapOn(centre);
            seat.design = 0;
        }
        if (m.ownsCoopProgress())
            saveCityCheckpoint(m.mission, m.difficulty, CityCampaignSlot::Cooperative);
        m.loaded = true;
    }
    m.layout();
    if (m.split()) {
        m.mice.poll(SDL_GetKeyboardFocus() != nullptr, [&](const SDL_Event &e) { m.device(e, 1, 1); });
    }
    for (auto &s : m.seats)
        s.map.updateCamera(dt);
    if (m.network) {
        m.network->poll();
        if (!m.network->error().empty()) {
            if (!m.network->isHost()) {
                if (!m.finished() && onConnectionLost)
                    onConnectionLost(m.network->error());
                return -1;
            }
            m.status = m.network->error();
        }
    }
    if (!m.status.empty())
        return 0;
    // Advance three 16 ms DuneCity cycles per input turn, independent of rendering.
    constexpr float step = .016f, turn = step * 3;
    m.accumulated = std::min(m.accumulated + dt, turn * 3);
    while (m.accumulated >= turn && m.status.empty()) {
        std::array<PlayerOrders, 2> commands;
        if (m.network) {
            const auto fingerprint = m.network->cycle() % 20 == 0 ? matchStateDigest(game) ^ m.content : 0;
            auto orders = m.network->exchange(m.pending[0], fingerprint);
            if (!orders)
                break;
            commands = std::move(*orders);
        } else {
            commands.swap(m.pending);
        }
        const bool wasPaused = m.paused();
        for (size_t seat = 0; seat < commands.size(); ++seat) {
            GameMan::PlayerView view(game, commanderHouse(m.houses, seat));
            for (const auto &order : commands[seat]) {
                if (m.finished()) {
                    if (order.kind == OrderKind::Ready)
                        m.ready[seat] = true;
                } else if (order.kind == OrderKind::MatchSpeed) {
                    if ((m.split() || seat == 0) && (order.x == -1 || order.x == 1)) {
                        m.speed = std::clamp(m.speed + order.x, 1, 10);
                        Settings::Instance()->setNetworkGameSpeed(m.speed);
                    }
                } else if (order.kind == OrderKind::MatchPause) {
                    if (order.argument == m.pauseRevision) {
                        if (!m.paused())
                            m.pausedBy = seat;
                        ++m.pauseRevision;
                    }
                } else if (!wasPaused && order.kind != OrderKind::Ready) {
                    applyPlayerOrder(game, order);
                }
            }
        }
        m.accumulated -= turn;
        if (m.finished()) {
            if (m.ready[0] && (m.ready[1] || (m.network && m.network->continuingAlone()))) {
                if (!m.duel && m.outcome == SkirmishOutcome::Victory && m.mission == 10) {
                    if (m.ownsCoopProgress())
                        saveCityCheckpoint(1, m.difficulty, CityCampaignSlot::Cooperative);
                    return -1;
                }
                if (!m.duel && m.outcome == SkirmishOutcome::Victory)
                    ++m.mission;
                ++m.round;
                m.ready = {};
                m.outcome = SkirmishOutcome::Ongoing;
                m.resultText.clear();
                m.loaded = false;
                m.accumulated = 0;
                break;
            }
            continue;
        }
        if (wasPaused)
            continue;
        for (int tick = 0; tick < 3; ++tick)
            game.Update(step);
        m.outcome = m.duel ? game.getSkirmishOutcome() : game.cityMissionOutcome();
        if (m.finished()) {
            if (m.paused()) ++m.pauseRevision;
            if (m.outcome == SkirmishOutcome::Draw)
                m.resultText = "Draw";
            else if (m.duel)
                m.resultText = m.outcome == SkirmishOutcome::Victory ? "Atreides win" : "Harkonnen team wins";
            else
                m.resultText = m.outcome == SkirmishOutcome::Victory ? "Victory" : "Defeat";
        }
    }
    return 0;
}
