#include "LiveGraphics.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <stdexcept>
#include <string_view>
#include <eastwood/Exception.h>
#include <eastwood/IniFile.h>

#include "Application.h"
#include "MentatSilhouette.h"
#include "mmath.h"
#include "CockpitGeometry.h"
#include "CampaignCheckpoint.h"
#include "Colours.h"
#include "DataCache.h"
#include "GameData.h"
#include "GameMan.h"
#include "Network/MatchOrders.h"
#include "ResMan.h"
#include "Settings.h"
#include "objects/BuilderClass.h"
#include "objects/AirUnit.h"
#include "objects/Harvester.h"
#include "objects/WeaponClass.h"
#include "states/SingleMenu.h"
#include "states/SkirmishGame.h"

namespace {

void require(bool condition, std::string_view message)
{
    if (!condition)
        throw std::runtime_error(std::string(message));
}

void frame(float seconds = .04f)
{
    auto* app = Application::Instance();
    app->RootState()->Execute(seconds);
    app->RootWidget()->draw(app->Screen(), SPoint());
}

void click(SPoint point)
{
    auto* widget = Application::Instance()->RootWidget();
    require(widget->handleButtonDown(SDL_BUTTON_LEFT, point) &&
            widget->handleButtonUp(SDL_BUTTON_LEFT, point),
            "unhandled campaign click at " + std::to_string(point.x) + "," + std::to_string(point.y));
}

void mouseButton(SDL_EventType type, uint8_t button, SPoint point)
{
    SDL_Event event{};
    event.type = type;
    event.button.button = button;
    event.button.x = point.x;
    event.button.y = point.y;
    event.button.clicks = 1;
    require(SDL_PushEvent(&event), "could not send mouse button input");
    Application::Instance()->HandleEvents();
}

void scroll(SPoint point, int steps, SDL_MouseWheelDirection direction = SDL_MOUSEWHEEL_NORMAL)
{
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.integer_y = steps;
    event.wheel.direction = direction;
    event.wheel.mouse_x = point.x;
    event.wheel.mouse_y = point.y;
    require(SDL_PushEvent(&event), "could not send mouse wheel input");
    Application::Instance()->HandleEvents();
}

bool active(std::string_view name)
{
    auto* current = Application::Instance()->RootState()->GetCurrentState();
    return current && current->GetName() == name;
}

void dismissBriefing()
{
    frame();
    require(active("MentatInfoMenuState"), "missing Mentat briefing or debriefing");
    frame();
    click(SPoint(218, 176).getScaled());
    frame();
    require(active("SkirmishGameState"), "mission did not become active");
}

void watchCutscene()
{
    require(active("CutSceneState"), "missing house cutscene");
    int frames = 0;
    while (active("CutSceneState") && frames < 3000) {
        frame(.12f);
        ++frames;
    }
    require(frames > 30 && !active("CutSceneState"), "cutscene stalled or ended prematurely");
}

std::shared_ptr<BuilderClass> localYard(GameMan& game)
{
    auto& player = game.LocalPlayer();
    std::shared_ptr<BuilderClass> yard;
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second)
            if (object->getOwner() == player && object->getObjectName() == "Const Yard")
                yard = std::dynamic_pointer_cast<BuilderClass>(object);
    require(yard && !yard->constructionOptions().empty(), "missing construction yard");
    return yard;
}

void harvestQuota(GameMan& game)
{
    auto& player = game.LocalPlayer();
    const auto yard = localYard(game);
    const auto& options = yard->constructionOptions();
    auto refinery = std::find_if(options.begin(), options.end(),
        [](const auto& plan) { return plan.structure == "Refinery"; });
    require(refinery != options.end(), "refinery unavailable");
    bool placed = false;
    for (int y = 0; !placed && y < game.GetMap()->h; ++y)
        for (int x = 0; !placed && x < game.GetMap()->w; ++x)
            placed = yard->placeBuilding(player, SPoint(x, y), refinery - options.begin());
    require(placed, "no legal refinery site");
    for (int i = 0; i < 100000 && game.getCampaignOutcome() == SkirmishOutcome::Ongoing; ++i)
        game.Update(.08f);
    require(player.getStoredSpice() >= game.campaignObjective().quota, "harvest quota not reached");
}

void checkCityProduction(GameMan& game)
{
    auto& player = game.LocalPlayer();
    std::shared_ptr<BuilderClass> factory;
    ObjectPtr enemyTank, victim;
    std::vector<ObjectPtr> research;
    int sonicBefore = 0;
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second) {
            const auto& name = object->getObjectName();
            if (object->getOwner() == player) {
                if (name == "Heavy Fctry") factory = std::dynamic_pointer_cast<BuilderClass>(object);
                if (name == "IX") research.push_back(object);
                if (name == "Sonic Tank") ++sonicBefore;
                if (name == "Tank") victim = object;
            } else if (name == "Tank") enemyTank = object;
        }
    require(factory && !research.empty() && enemyTank && victim, "missing Ash Quarter fixture");
    const auto& options = factory->unitOptions();
    const auto sonic = std::find_if(options.begin(), options.end(), [](const auto& recipe) {
        return recipe.unit == "Sonic Tank";
    });
    require(sonic != options.end(), "missing Atreides sonic tank");
    const auto option = static_cast<size_t>(sonic - options.begin());
    const int before = player.getCredits();
    require(factory->queueUnit(player, option) && !factory->queueUnit(player, option) &&
            factory->queuedUnit()->unit == "Sonic Tank" && player.getCredits() == before - sonic->cost,
            "factory lost or charged twice for the selected design");
    for (const auto& structure : research) structure->destroy();
    factory->update(sonic->seconds / factory->healthFraction() + 1);
    require(!factory->isProducingUnit() && !factory->queueUnit(player, option),
            "research loss cancelled a paid order or allowed another one");
    int sonicAfter = 0;
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second)
            if (object->getOwner() == player && object->getObjectName() == "Sonic Tank")
                ++sonicAfter;
    require(sonicAfter == sonicBefore + 1, "factory delivered a different unit");
    victim->handleDamage(victim->getHealth(), enemyTank);
    const auto& attacker = game.cityForces(static_cast<HOUSETYPE>(enemyTank->getOwner().getHouse()));
    const auto& defender = game.cityForces(static_cast<HOUSETYPE>(player.getHouse()));
    require(attacker.reward[0] > 0 && defender.losses[0] == 300, "combat did not update the house records");
    game.Update(14.0f);
    game.Update(1.1f);
    bool enemyOrderedVehicle = false;
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second) {
            if (object->getOwner().getTeam() == player.getTeam()) continue;
            const auto builder = std::dynamic_pointer_cast<BuilderClass>(object);
            if (builder && builder->queuedUnit() &&
                CityForces::slot(builder->queuedUnit()->unit) < CityForces::units.size())
                enemyOrderedVehicle = true;
        }
    require(enemyOrderedVehicle, "the city opponent failed to order a military vehicle");
}

void checkCity()
{
    auto* root = Application::Instance()->RootState();
    auto& game = *GameMan::Instance();
    for (int mission = 1; mission <= 10; ++mission) {
        require(game.LoadScenario(cityCampaignPath(mission), HOUSE_ATREIDES, true, 0, true),
                "city campaign map did not load");
        require(game.GetMap()->w >= 96 && game.GetMap()->h >= 96 && !game.cityBriefing.empty(),
                "missing city map or briefing");
        if (mission == 8) {
            ObjectPtr mcv;
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto& [id, unit] : group->second)
                    if (unit->getOwner() == game.LocalPlayer() && unit->getObjectName() == "MCV")
                        mcv = unit;
            require(bool(mcv), "Tuono Crossing did not supply an MCV");
            MapWidget commander;
            commander.setSize({320, 200});
            commander.centerMapOn(mcv->getPosition());
            const auto point = (mcv->getPosition() - commander.visibleTiles().getPosition()) * BLOCKSIZE + BLOCKSIZE / 2;
            commander.handleButtonDown(SDL_BUTTON_LEFT, point);
            commander.handleButtonUp(SDL_BUTTON_LEFT, point);
            PlayerOrder queued{};
            commander.sendOrder = [&](const PlayerOrder& order) { queued = order; return true; };
            KeyInput deploy{SDLK_D, SDL_KMOD_NONE}, stop{SDLK_S, SDL_KMOD_NONE};
            require(commander.handleKeyDown(&deploy) && queued.kind == OrderKind::Deploy &&
                    queued.object == mcv->getObjectID(), "MCV deployment did not reach the order queue");
            mcv->setStatus(STATUS_MOVING);
            require(!applyPlayerOrder(game, queued), "moving MCV deployed during the turn");
            commander.handleKeyDown(&stop);
            require(queued.kind == OrderKind::Stop && applyPlayerOrder(game, queued),
                    "rejected deployment lost the selected MCV");
            auto* map = game.GetMap();
            bool deployed = false;
            for (int y = 1; y < map->h - 1 && !deployed; ++y)
                for (int x = 1; x < map->w - 1 && !deployed; ++x) {
                    const SPoint tile(x, y);
                    if (map->getCell(tile)->isRock() && !map->getCell(tile)->hasAGroundObject()) {
                        mcv->setPosition(tile);
                        deployed = game.deployCityMCV(mcv);
                    }
                }
            require(deployed, "MCV failed to deploy on open rock");
        }
        localYard(game);
        if (mission == 3)
            checkCityProduction(game);
        if (mission == 7) {
            // The authored wall opens twelve minutes into the mission.
            game.Update(720.0f);
            require(game.cityCaption().find("breached") != std::string::npos, "missing Shield Wall event");
            int worms = 0;
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto& [id, object] : group->second)
                    if (object->getObjectName() == "Sandworm")
                        ++worms;
            require(worms == 2, "missing breach worms");
        }
        game.Update(.04f);
    }
    root->PushState(new SkirmishGameState(HOUSE_ATREIDES, 1, SkirmishGameState::Mode::City));
    frame();
    frame();
    auto& player = game.LocalPlayer();
    const auto yard = localYard(game);
    const auto& options = yard->constructionOptions();
    auto* map = game.GetMap();
    auto* widget = Application::Instance()->RootWidget();
    const auto screen = Settings::Instance()->GetResolution();
    const int sidebarY = 56 + 118 +
        DataCache::Instance()->getGameData("UI_RoundBall")->getImage(HOUSE_ATREIDES)->getSize().y;
    click(SPoint(screen.x - 72, sidebarY + 10));
    require(yard->getStatus(STATUS_SELECTED), "sidebar did not select the local construction yard");
    KeyInput yardShortcut{SDLK_G, SDL_KMOD_NONE};
    require(widget->handleKeyDown(&yardShortcut), "could not select the construction yard");
    widget->handleKeyUp(&yardShortcut);
    frame();
    const SPoint previousPlan(screen.x - 106, sidebarY + 32);
    const SPoint nextPlan(screen.x - 42, sidebarY + 32);
    const SPoint planButton(screen.x - 72, sidebarY + 10);
    click(nextPlan);
    click(previousPlan);
    click(SPoint(screen.x - 72, sidebarY + 10)); // Enter placement.
    const auto creditsBeforeOptions = player.getCredits();
    click(SPoint(114, 12));
    require(active("OptionsMenuState"), "battle Options button did not open settings");
    frame();
    auto* settings = Settings::Instance();
    const auto sound = settings->GetSound();
    const int optionsRow = std::min(screen.y / 2 + 36, screen.y - (12 * 22 + 55)) + 55;
    const SPoint soundToggle(screen.x / 2, optionsRow + 2 * 22);
    click(soundToggle);
    require(settings->GetSound() != sound, "in-battle sound setting did not change");
    click(soundToggle);
    const int oldSpeed = settings->GetGameSpeed();
    const bool increaseSpeed = oldSpeed < 10;
    const int updatedSpeed = oldSpeed + (increaseSpeed ? 1 : -1);
    const int scaleLeft = screen.x / 2 - 90 - 15 + 9;
    click(SPoint(scaleLeft + (increaseSpeed ? 10 : 30), optionsRow + 6 * 22));
    click(SPoint(screen.x / 2, optionsRow + 10 * 22)); // Ok.
    require(settings->GetGameSpeed() == updatedSpeed, "game speed did not apply on return from Options");
    require(ResMan::Instance()->readText("CONFIG:config.py").find("'game_speed' : " +
            std::to_string(updatedSpeed) + ",") != std::string::npos, "game speed did not save");
    frame();
    require(active("SkirmishGameState") && game.GetMap() == map &&
            player.getCredits() == creditsBeforeOptions && yard->getStatus(STATUS_SELECTED),
            "leaving options lost the battle, credits or selection");
    const auto keyPress = [&](SDL_Keycode key, SDL_Keymod modifiers = SDL_KMOD_NONE,
                              SDL_EventType type = SDL_EVENT_KEY_DOWN, bool repeat = false) {
        SDL_Event event{};
        event.type = type;
        event.key.down = type == SDL_EVENT_KEY_DOWN;
        event.key.repeat = repeat;
        event.key.key = key;
        event.key.mod = modifiers;
        require(SDL_PushEvent(&event), "could not send battle shortcut");
        Application::Instance()->HandleEvents();
    };
    keyPress(SDLK_F6);
    scroll(planButton, -1);
    const auto pausedBattle = matchStateDigest(game);
    const auto pausedRng = randomEngine;
    const auto* battleRoot = Application::Instance()->RootWidget();
    const auto graphicsKey = LiveGraphics::shortcut();
    const auto checkBattle = [&](bool expected) {
        require(LiveGraphics::requested() == expected, "unexpected graphics shortcut state");
        require(active("SkirmishGameState") && Application::Instance()->RootWidget() == battleRoot &&
                game.GetMap() == map, "graphics shortcut replaced the battle view");
        require(yard->getStatus(STATUS_SELECTED), "graphics shortcut lost the selected yard");
        require(matchStateDigest(game) == pausedBattle && randomEngine == pausedRng,
                "graphics shortcut changed paused simulation or RNG");
    };
    checkBattle(false);
    for (int i = 0; i < 8; ++i) {
        const bool enhanced = i % 2 == 0;
        keyPress(graphicsKey, SDL_KMOD_CTRL);
        checkBattle(!enhanced);
        keyPress(graphicsKey, SDL_KMOD_CTRL, SDL_EVENT_KEY_UP);
        checkBattle(!enhanced);
        keyPress(graphicsKey);
        checkBattle(enhanced);
        keyPress(graphicsKey, SDL_KMOD_NONE, SDL_EVENT_KEY_DOWN, true);
        checkBattle(enhanced);
        keyPress(graphicsKey, SDL_KMOD_NONE, SDL_EVENT_KEY_UP);
        checkBattle(enhanced);
    }
    frame(2.0f);
    require(matchStateDigest(game) == pausedBattle, "F6 left the battle running");
    keyPress(SDLK_O, SDL_KMOD_CTRL);
    require(active("SkirmishGameState"), "modified O opened Options");
    keyPress(SDLK_O);
    require(active("OptionsMenuState"), "O did not open the battle Options menu");
    frame();
    click(SPoint(scaleLeft + (increaseSpeed ? 30 : 10), optionsRow + 6 * 22));
    keyPress(SDLK_ESCAPE, SDL_KMOD_CTRL);
    require(active("OptionsMenuState"), "modified Escape closed Options");
    keyPress(SDLK_ESCAPE);
    frame(2.0f);
    require(active("SkirmishGameState") && game.GetMap() == map && matchStateDigest(game) == pausedBattle,
            "Escape did not return to the same paused battle");
    require(settings->GetGameSpeed() == oldSpeed &&
            ResMan::Instance()->readText("CONFIG:config.py").find("'game_speed' : " +
                std::to_string(oldSpeed) + ",") != std::string::npos, "Escape did not save game speed");
    keyPress(SDLK_F6);
    frame(); // The road placement below verifies that the resumed battle accepts orders.
    bool roadDrawn = false;
    const auto road = std::find_if(options.begin(), options.end(), [](const auto& option) {
        return option.structure == "Road";
    });
    require(road != options.end(), "missing road construction plan");
    // The yard is centered after G. Cycle backwards from the first recipe
    // to Road, then confirm the order by clicking a visible map tile.
    MapWidget sidebarView;
    sidebarView.setSize(UPoint(std::min<int>(screen.x - 144, map->w * BLOCKSIZE),
                              std::min<int>(screen.y - 56, map->h * BLOCKSIZE)));
    sidebarView.centerMapOn(yard->getPosition());
    const auto view = sidebarView.visibleTiles();
    const std::size_t backwardsToRoad = (options.size() - (road - options.begin())) % options.size();
    scroll(SPoint(30, sidebarY + 10), -1); // The map is outside the production controls.
    scroll(planButton, -static_cast<int>(backwardsToRoad), SDL_MOUSEWHEEL_FLIPPED);
    click(planButton);
    scroll(planButton, -1); // While placing, keep the active plan.
    const int beforeRoad = player.getCredits();
    const auto pixelForTile = [&](SPoint tile) {
        return (tile - view.getPosition()) * BLOCKSIZE + SPoint(0, 56);
    };
    const SPoint tileCenter(BLOCKSIZE / 2, BLOCKSIZE / 2);
    const auto expectOutline = [&](SPoint tile, uint32_t colour) {
        const auto corner = pixelForTile(tile);
        widget->handleMotion(corner + tileCenter);
        auto* app = Application::Instance();
        widget->draw(app->Screen(), {});
        const auto observed = app->Screen().getPixel(corner + SPoint(BLOCKSIZE / 2, 0));
        require(observed == colour, "wrong construction footprint colour: expected " + std::to_string(colour) +
                ", got " + std::to_string(observed));
    };
    expectOutline(yard->getPosition(), COLOUR_RED);
    click(pixelForTile(yard->getPosition()) + tileCenter);
    require(player.getCredits() == beforeRoad, "invalid road changed credits");
    bool sidebarRoadPlaced = false;
    for (int y = view.y; y < view.y + view.h && !sidebarRoadPlaced; ++y)
        for (int x = view.x; x < view.x + view.w && !sidebarRoadPlaced; ++x) {
            const SPoint tile(x, y);
            const auto pixel = pixelForTile(tile) + tileCenter;
            if (pixel.x >= screen.x - 144 || pixel.y >= screen.y ||
                !map->getCell(tile)->isExplored(player.getPlayerNumber()) ||
                !yard->canPlaceBuilding(tile, road - options.begin()))
                continue;
            expectOutline(tile, COLOUR_LIGHTGREEN);
            click(SPoint(screen.x - 72, sidebarY + 32)); // Cancel placement.
            require(yard->getStatus(STATUS_SELECTED) && player.getCredits() == beforeRoad,
                    "sidebar cancellation changed selection or credits");
            click(pixel);
            require(map->getCell(tile)->roadOwner() < 0 && player.getCredits() == beforeRoad,
                    "sidebar cancellation left the road tool active");
            keyPress(SDLK_G);
            frame();
            click(planButton);
            expectOutline(tile, COLOUR_LIGHTGREEN);
            mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, planButton);
            mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, planButton);
            require(yard->getStatus(STATUS_SELECTED), "leaving placement deselected the yard");
            click(pixel);
            require(map->getCell(tile)->roadOwner() < 0 && player.getCredits() == beforeRoad,
                    "clicking the active road plan left placement armed");
            keyPress(SDLK_G);
            frame();
            keyPress(SDLK_P);
            expectOutline(tile, COLOUR_LIGHTGREEN);
            keyPress(SDLK_P);
            click(pixel);
            require(map->getCell(tile)->roadOwner() < 0 && player.getCredits() == beforeRoad,
                    "P did not cancel the active construction plan");
            keyPress(SDLK_G);
            frame();
            keyPress(SDLK_P);
            keyPress(SDLK_P, SDL_KMOD_CTRL);
            expectOutline(tile, COLOUR_LIGHTGREEN);
            keyPress(SDLK_F6);
            keyPress(SDLK_P);
            widget->handleButtonDown(SDL_BUTTON_LEFT, pixel);
            widget->handleButtonUp(SDL_BUTTON_LEFT, pixel);
            widget->handleButtonDown(SDL_BUTTON_RIGHT, pixel);
            widget->handleButtonUp(SDL_BUTTON_RIGHT, pixel);
            keyPress(SDLK_ESCAPE);
            require(active("SkirmishGameState") && map->getCell(tile)->roadOwner() < 0 &&
                    player.getCredits() == beforeRoad, "paused road tool accepted input");
            keyPress(SDLK_F6);
            expectOutline(tile, COLOUR_LIGHTGREEN);
            click(pixel);
            sidebarRoadPlaced = map->getCell(tile)->roadOwner() == player.getHouse();
        }
    require(sidebarRoadPlaced && player.getCredits() == beforeRoad - road->cost,
            "cycling backwards and placing through the sidebar did not build a road");
    // End the road tool before the remaining city tests.
    keyPress(SDLK_ESCAPE);
    MapWidget drawing;
    drawing.setSize(UPoint(3 * BLOCKSIZE, BLOCKSIZE));
    for (int y = 0; y < map->h && !roadDrawn; ++y)
        for (int x = 0; x + 2 < map->w && !roadDrawn; ++x) {
            bool clear = true;
            for (int dx = 0; dx < 3; ++dx) {
                auto* cell = map->getCell(SPoint(x+dx, y));
                clear &= cell->isRock() && !cell->isMountain() && !cell->hasAGroundObject() &&
                         cell->isExplored(player.getPlayerNumber()) && cell->roadOwner() < 0;
            }
            if (!clear)
                continue;
            drawing.setMapPosition(SPoint(x, y));
            drawing.beginBuildingPlacement(yard->getObjectID(), road - options.begin());
            drawing.handleButtonDown(SDL_BUTTON_LEFT, SPoint(1, 1));
            if (map->getCell(SPoint(x, y))->roadOwner() == player.getHouse()) {
                const int afterFirst = player.getCredits();
                drawing.handleMotion(SPoint(2*BLOCKSIZE+1, 1));
                require(player.getCredits() == afterFirst - 2 * road->cost &&
                        map->getCell(SPoint(x+2, y))->roadOwner() == player.getHouse(), "disconnected road stroke");
                roadDrawn = true;
            }
            drawing.handleButtonUp(SDL_BUTTON_LEFT, SPoint(2*BLOCKSIZE+1, 1));
        }
    require(roadDrawn, "could not draw a road through the native map widget");
    const auto build = [&](const char* name) {
        const auto plan = std::find_if(options.begin(), options.end(), [name](const auto& option) {
            return option.structure == name;
        });
        require(plan != options.end(), name);
        auto* map = game.GetMap();
        const int balance = player.getCredits();
        for (int y = 0; y < map->h; ++y)
            for (int x = 0; x < map->w; ++x)
                if (yard->placeBuilding(player, SPoint(x,y), plan - options.begin())) {
                    require(player.getCredits() == balance - plan->cost, "wrong city construction cost");
                    return;
                }
        throw std::runtime_error(std::string("could not place ") + name);
    };
    build("Road");
    build("Windtrap");
    build("Residential Zone");
    build("Commercial Zone");
    build("Industrial Zone");
    frame();
    const int balance = player.getCredits();
    for (int day = 0; day < 96; ++day)
        game.Update(2.5f);
    require(game.cityCaption().find("Pop 0 ") == std::string::npos, "city did not grow");
    require(player.getCredits() > balance && player.getStoredSpice() == 0, "tax counted as harvested spice");
    const auto running = game.cityCaption();
    game.Update(120, false);
    require(game.cityCaption() == running, "city advanced with battle paused");
    game.changeCityTax(20);
    require(game.cityCaption().find("Tax 20%") != std::string::npos, "tax cap");
    game.changePoliceFunding(-25);
    require(game.policeFunding() == 75, "police budget");
    frame();
    root->PopState();
    frame();
    require(!game.isCityGame(), "city rules leaked into next game");

    // Walk the campaign UI and its checkpoint boundary. Remove enemy buildings
    // to isolate the transitions from battle tactics, as in the retail campaign.
    ResMan::Instance()->writeText("CONFIG:city-campaign.txt", "1\n");
    require(loadCityProgress().difficulty == CityDifficulty::Easiest, "old city checkpoint lost its default");
    root->PushState(new SingleMenuState());
    frame();
    const auto resolution = Settings::Instance()->GetResolution();
    const auto menuRow = [&](int row) {
        click(SPoint(resolution.x / 2, resolution.y / 2 + 91 + row * 22));
        frame();
    };
    menuRow(4);
    require(active("CityCampaignMenu"), "city campaign setup did not open");
    menuRow(1); // Easiest -> Easy -> Medium.
    menuRow(1);
    menuRow(0);
    for (int mission = 1; mission <= 10; ++mission) {
        dismissBriefing();
        const auto progress = loadCityProgress();
        require(progress.mission == mission && progress.difficulty == CityDifficulty::Medium,
                "city campaign checkpoint lost the mission or difficulty");
        if (mission == 1)
            require(game.GetPlayer(HOUSE_HARKONNEN).getCredits() == 25000 &&
                    game.cityBriefing.find("2m 0s") != std::string::npos,
                    "Sihaya Basin did not scale enemy credits and grace together");
        if (mission == 4)
            require(!game.cityPlaneBuildTime() && !game.cityPlaneFreePerAirport(),
                    "the next city mission lost the saved airplane rules");
        if (mission == 3) {
            require(game.LocalPlayer().getCredits() == 14000 && game.GetPlayer(HOUSE_HARKONNEN).getCredits() == 23100 &&
                    game.GetPlayer(HOUSE_MERCENARY).getCredits() == 13200,
                    "Ash Quarter starting funds did not respect each house and difficulty");
            click(SPoint(screen.x - 42, sidebarY + 32));
            ObjectPtr airport;
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto& [id, object] : group->second)
                    if (object->getOwner() == game.LocalPlayer() && object->getObjectName() == "Airport")
                        airport = object;
            require(airport && airport->getStatus(STATUS_SELECTED), "sidebar did not select the local Airport");
            require(airport->getSize() == SPoint(2, 2) * BLOCKSIZE, "authored Airport footprint changed");
            const auto terminal = std::dynamic_pointer_cast<BuilderClass>(airport);
            require(terminal && terminal->getUnitProduction() && terminal->getUnitProduction()->unit == "City Airplane",
                    "selected Airport did not expose a city airplane");
            frame(3.f); // Publish the city's first power balance.
            require(game.cityHasPower(HOUSE_ATREIDES), "Ash Quarter Airport lacked power");
            const int beforePlane = game.LocalPlayer().getCredits();
            click(planButton);
            require(terminal->queuedUnit() && game.LocalPlayer().getCredits() == beforePlane - 1500,
                    "Airport button did not start one paid airplane");
            frame(28.8f);
            require(terminal->productionPercent() == 50, "airplane did not reach half production");
            click(SPoint(114, 12));
            frame(0);
            require(active("OptionsMenuState"), "city Options did not open");
            click(SPoint(screen.x / 2, optionsRow + 7 * 22)); // City planes: timed -> instant.
            click(SPoint(screen.x / 2, optionsRow + 8 * 22)); // Disable new purchases.
            click(SPoint(screen.x / 2, optionsRow + 10 * 22)); // Save and return.
            frame(0);
            require(active("SkirmishGameState") && !game.cityPlaneBuildTime() && !game.cityPlanePurchase() &&
                    terminal->productionPercent() == 50,
                    "changing future orders disturbed the paid airplane");
            require(ResMan::Instance()->readText("CONFIG:config.py").find("'city_plane_build_time' : False") !=
                    std::string::npos, "city plane build time did not save");
            require(ResMan::Instance()->readText("CONFIG:config.py").find("'city_plane_purchase' : False") !=
                    std::string::npos, "city plane purchase rule did not save");
            frame(28.8f);
            const auto runway = airport->getPosition() + airport->getSize() / (2 * BLOCKSIZE) + SPoint(3, 0);
            require(!terminal->isProducingUnit() && game.GetMap()->getCell(runway)->hasAirUnit(),
                    "paid airplane did not launch on the runway");
            ObjectPtr plane;
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto& [id, object] : group->second)
                    if (object->getObjectName() == "City Airplane" && object->getOwner() == game.LocalPlayer())
                        plane = object;
            require(plane && plane->getPosition() == runway, "purchased airplane has wrong owner or launch tile");
            for (int i = 0; i < 60 && plane->getPosition() == runway; ++i)
                frame();
            const int heading = runway.x > game.GetMap()->w - 20 ? -1 : 1;
            require(plane->getPosition() == runway + SPoint(heading, 0), "airplane did not fly along the runway");
            const auto sprite = DataCache::Instance()->getGameData("city.city_plane")->getImage(HOUSE_ATREIDES);
            Uint32 key = 0;
            require(sprite->getSize() == UPoint(128, 16) && SDL_GetSurfaceColorKey(sprite->getSurface(), &key) &&
                    sprite->getPixel({0, 0}) == key, "airplane background is opaque");
            for (unsigned heading = 0; heading < 8; ++heading) {
                bool visible = false;
                for (unsigned y = 0; y < 16; ++y)
                    for (unsigned x = 0; x < 16; ++x)
                        visible |= sprite->getPixel(UPoint(heading * 16 + x, y)) != key;
                require(visible, "airplane has an empty heading");
            }

            auto* widgets = Application::Instance()->RootWidget();
            frame(0);
            const int disabledBalance = game.LocalPlayer().getCredits();
            widgets->handleButtonDown(SDL_BUTTON_LEFT, planButton);
            widgets->handleButtonUp(SDL_BUTTON_LEFT, planButton);
            require(!terminal->canProduceUnit() && !terminal->queuedUnit() &&
                    !game.GetMap()->getCell(runway)->hasAirUnit() && game.LocalPlayer().getCredits() == disabledBalance,
                    "disabled airplane purchase charged credits or launched a plane");
            click(SPoint(114, 12));
            frame(0);
            click(SPoint(screen.x / 2, optionsRow + 8 * 22)); // Re-enable purchases.
            click(SPoint(screen.x / 2, optionsRow + 10 * 22));
            frame(0);
            require(game.cityPlanePurchase() && terminal->canProduceUnit(),
                    "re-enabling purchases did not restore the Airport order");

            // Fill the remaining nine slots, then try buying an eleventh plane through the panel.
            std::vector<uint32_t> fleet;
            for (unsigned x = 0; x < 9; ++x) {
                const auto extra = game.LocalPlayer().placeUnit("City Airplane", UPoint(x, 0));
                require(bool(extra), "could not populate the test fleet");
                fleet.push_back(extra->getObjectID());
            }
            frame(0);
            const int cappedBalance = game.LocalPlayer().getCredits();
            widgets->handleButtonDown(SDL_BUTTON_LEFT, planButton);
            widgets->handleButtonUp(SDL_BUTTON_LEFT, planButton);
            require(!terminal->queuedUnit() && game.LocalPlayer().getCredits() == cappedBalance &&
                    !terminal->canProduceUnit(), "Airport accepted an eleventh airplane");
            for (const auto id : fleet)
                game.removeObject(id);
            require(terminal->canProduceUnit(), "Airport did not reopen after the fleet shrank");
            frame(0);
            const int instantBalance = game.LocalPlayer().getCredits();
            click(planButton);
            require(!terminal->queuedUnit() && game.GetMap()->getCell(runway)->hasAirUnit() &&
                    game.LocalPlayer().getCredits() == instantBalance - 1500,
                    "instant purchase did not charge and launch on the same click");
            frame(0);
            widgets->handleButtonDown(SDL_BUTTON_LEFT, planButton);
            widgets->handleButtonUp(SDL_BUTTON_LEFT, planButton);
            require(!terminal->canProduceUnit() && game.LocalPlayer().getCredits() == instantBalance - 1500,
                    "instant purchase charged again with the runway occupied");
            const auto origin = game.getTacticalPos();
            SPoint emptyTile(-1, -1);
            for (int y = 1; y < 6 && emptyTile.x < 0; ++y)
                for (int x = 1; x < 12 && emptyTile.x < 0; ++x)
                    if (const auto tile = origin + SPoint(x, y); game.GetMap()->cellExists(tile) &&
                        !game.GetMap()->getCell(tile)->getObject())
                        emptyTile = SPoint(x, y);
            require(emptyTile.x >= 0, "no empty terrain in the opening view");
            const auto emptyPoint = emptyTile * BLOCKSIZE + SPoint(BLOCKSIZE / 2, 56 + BLOCKSIZE / 2);
            click(emptyPoint);
            frame(0);
            require(!airport->getStatus(STATUS_SELECTED), "could not clear the Airport selection");
            click(SPoint(screen.x - 106, sidebarY + 32));
            frame(0);
            std::shared_ptr<BuilderClass> producer;
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto& [id, object] : group->second)
                    if (object->getOwner() == game.LocalPlayer() && object->getStatus(STATUS_SELECTED))
                        producer = std::dynamic_pointer_cast<BuilderClass>(object);
            require(producer && producer->canProduceUnit(), "sidebar did not select an available producer");
            auto& commander = game.LocalPlayer();
            commander.addCredits(7);
            const int credits = commander.getCredits();
            const int spice = commander.getStoredSpice();
            const auto& catalog = producer->unitOptions();
            std::size_t selectedRecipe = 1;
            while (selectedRecipe < catalog.size() && !producer->canProduceUnit(selectedRecipe))
                ++selectedRecipe;
            require(selectedRecipe < catalog.size(), "test factory lacks a second available unit");
            const auto& recipe = catalog[selectedRecipe];
            require(widget->handleButtonDown(SDL_BUTTON_LEFT, planButton), "could not press the first recipe");
            scroll(planButton, -static_cast<int>(selectedRecipe));
            widget->handleButtonUp(SDL_BUTTON_LEFT, planButton);
            require(!producer->queuedUnit() && commander.getCredits() == credits,
                    "releasing a button ordered the replacement recipe");
            click(planButton);
            require(producer->queuedUnit() == &recipe && game.LocalPlayer().getCredits() == credits - recipe.cost &&
                    producer->productionPercent() == 0, "sidebar did not start the advertised production");
            const int spentSpice = spice - commander.getStoredSpice();
            require(spentSpice > 0 && spentSpice < recipe.cost, "expected mixed production funds");
            scroll(planButton, -1); // While producing, keep the selected recipe.
            const float initialDuration = recipe.seconds / producer->healthFraction();
            frame(initialDuration * .5f);
            const auto progressPercent = producer->productionPercent();
            require(progressPercent >= 49 && progressPercent <= 50, "production did not advance to half complete");
            const SPoint holdTraining(screen.x - 106, sidebarY + 32);
            const SPoint cancelTraining(screen.x - 42, sidebarY + 32);
            const auto clickOrder = [&](uint8_t button) {
                mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, button, planButton);
                mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, button, planButton);
            };
            mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, planButton);
            mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT, holdTraining);
            require(!producer->trainingHeld(), "releasing outside the order held production");
            clickOrder(SDL_BUTTON_RIGHT);
            frame(recipe.seconds);
            require(producer->trainingHeld() && producer->productionPercent() == progressPercent,
                    "sidebar Hold did not keep the active order at the same progress");
            clickOrder(SDL_BUTTON_LEFT);
            frame(initialDuration * .25f);
            const int resumedPercent = producer->productionPercent();
            require(!producer->trainingHeld() && resumedPercent >= 74 && resumedPercent <= 75,
                    "sidebar Resume did not continue the same production order");
            click(holdTraining);
            keyPress(SDLK_F6);
            clickOrder(SDL_BUTTON_RIGHT);
            clickOrder(SDL_BUTTON_LEFT);
            frame(recipe.seconds);
            require(producer->trainingHeld() && producer->productionPercent() == resumedPercent,
                    "pausing the game disturbed the held order");
            keyPress(SDLK_F6);
            const int beforeCancel = commander.getCredits();
            const int spiceBeforeCancel = commander.getStoredSpice();
            clickOrder(SDL_BUTTON_RIGHT); // Cancel the held order.
            require(!producer->isProducingUnit() && !producer->trainingHeld() &&
                    commander.getCredits() == beforeCancel + recipe.cost &&
                    commander.getStoredSpice() == spiceBeforeCancel + spentSpice,
                    "cancel did not restore the paid credits and spice");
            require(!producer->cancelUnitProduction(commander), "idle producer refunded a second time");
            // Ash Quarter has a square map and a 100-pixel square inside the radar.
            const SPoint radarCenter(screen.x - 72, 56 + 10 + 50);
            mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, radarCenter);
            mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT, radarCenter);
            const SPoint groundRally((51 * game.GetMap()->w - 1) / 100, (51 * game.GetMap()->h - 1) / 100);
            require(producer->rallyPoint() == groundRally, "radar did not set the selected factory destination");
            click(SPoint(screen.x - 72, sidebarY + 10));
            require(producer->queuedUnit() == &recipe && commander.getCredits() == beforeCancel,
                    "producer did not reopen after cancellation");
            click(holdTraining);
            require(producer->trainingHeld(), "dedicated Hold button did not suspend production");
            click(holdTraining);
            require(!producer->trainingHeld(), "dedicated Resume button did not resume production");
            frame(initialDuration * .25f);
            require(std::abs(producer->productionPercent() - 25) <= 1, "factory missed its first quarter");
            producer->handleDamage(producer->getHealth() / 2);
            frame(initialDuration * .5f);
            require(producer->queuedUnit() == &recipe && std::abs(producer->productionPercent() - 50) <= 1,
                    "half-health factory did not slow down the active order");
            // Block the ground exits until the order is ready, then reopen them.
            const auto factoryTile = producer->getPosition();
            const auto factorySize = producer->getSize() / BLOCKSIZE;
            std::vector<std::pair<SPoint, int>> exits;
            for (int y = -1; y <= factorySize.y; ++y)
                for (int x = -1; x <= factorySize.x; ++x) {
                    const auto tile = factoryTile + SPoint(x, y);
                    if (!game.GetMap()->cellExists(tile))
                        continue;
                    auto* cell = game.GetMap()->getCell(tile);
                    if (cell->allowsUnit(false)) {
                        exits.emplace_back(tile, cell->getType());
                        cell->setType(Terrain_Mountain);
                    }
                }
            require(exits.size() >= 2, "factory needs multiple exits to check rally direction");
            frame(initialDuration + .1f);
            require(producer->isExitBlocked() && producer->queuedUnit() == &recipe,
                    "factory lost its completed order while all ground exits were blocked");
            for (const auto& [tile, terrain] : exits)
                game.GetMap()->getCell(tile)->setType(terrain);
            const auto nearest = std::min_element(exits.begin(), exits.end(), [&](const auto& a, const auto& b) {
                return blockDistance(a.first, groundRally) < blockDistance(b.first, groundRally);
            });
            frame(0);
            const auto trained = game.GetMap()->getCell(nearest->first)->getGroundObject();
            require(trained && trained->getObjectName() == recipe.unit, "ground unit missed the rally-facing exit");
            require(!producer->isProducingUnit(), "damaged factory did not deploy the reordered unit");
            require(trained->getOwner() == commander && trained->orderDestination() == groundRally * BLOCKSIZE + BLOCKSIZE / 2,
                    "trained unit did not receive the radar rally order");
            click(SPoint(screen.x - 72, sidebarY + 10));
            require(producer->isProducingUnit(), "could not queue a unit for the factory shortcut test");
            click(emptyPoint);
            frame(0);
            click(SPoint(screen.x - 106, sidebarY + 32));
            require(!producer->getStatus(STATUS_SELECTED) && producer->isProducingUnit(),
                    "factory shortcut selected a busy factory instead of an idle one");
            require(producer->cancelUnitProduction(commander), "could not clear the test production order");

            std::shared_ptr<BuilderClass> otherFactory;
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto& [id, object] : group->second)
                    if (object->getOwner() == commander && object->getStatus(STATUS_SELECTED))
                        otherFactory = std::dynamic_pointer_cast<BuilderClass>(object);
            require(otherFactory && otherFactory != producer && otherFactory->canProduceUnit(),
                    "no second factory available to check independent plan selection");
            click(planButton);
            require(otherFactory->queuedUnit() == otherFactory->getUnitProduction(),
                    "another factory inherited the first factory's plan");
            click(cancelTraining);

            require(widget->handleButtonDown(SDL_BUTTON_LEFT, planButton), "could not press the other factory plan");
            for (int attempt = 0; attempt < 10 && !producer->getStatus(STATUS_SELECTED); ++attempt)
                keyPress(SDLK_F);
            widget->handleButtonUp(SDL_BUTTON_LEFT, planButton);
            frame(0);
            require(producer->getStatus(STATUS_SELECTED), "could not return to the original factory");
            require(!otherFactory->queuedUnit() && !producer->queuedUnit(),
                    "releasing a button ordered a unit after switching factories");
            click(planButton);
            require(producer->queuedUnit() == &recipe, "original factory forgot its selected plan");
            click(cancelTraining);

            const auto cityYard = localYard(game);
            keyPress(SDLK_G);
            frame(0);
            const auto& cityPlans = cityYard->constructionOptions();
            const auto airportPlan = std::find_if(cityPlans.begin(), cityPlans.end(), [](const auto& plan) {
                return plan.structure == "Airport";
            });
            require(airportPlan != cityPlans.end() && airportPlan->footprint == SPoint(4, 4),
                    "new Airport did not advertise a four by four footprint");
            const int airportIndex = airportPlan - cityPlans.begin();
            scroll(planButton, -airportIndex);
            keyPress(SDLK_P);
            auto* cityMap = game.GetMap();
            MapWidget airportView;
            airportView.setSize(UPoint(screen.x - 144, screen.y - 56));
            airportView.centerMapOn(cityYard->getPosition());
            const auto airportTiles = airportView.visibleTiles();
            SPoint site(-1, -1);
            for (int y = airportTiles.y; y < airportTiles.y + airportTiles.h && site.x < 0; ++y)
                for (int x = airportTiles.x; x < airportTiles.x + airportTiles.w && site.x < 0; ++x)
                    if (const SPoint tile(x, y); cityYard->canPlaceBuilding(tile, airportIndex) &&
                        cityMap->getCell(tile)->isExplored(commander.getPlayerNumber()))
                        site = tile;
            require(site.x >= 0, "no legal Airport site in the centered city view");
            const int beforeAirport = commander.getCredits();
            const auto airportPoint = (site - airportTiles.getPosition()) * BLOCKSIZE +
                                      SPoint(BLOCKSIZE / 2, 56 + BLOCKSIZE / 2);
            mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, airportPoint);
            mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, airportPoint);
            const auto newAirport = cityMap->getCell(site)->getGroundObject();
            require(newAirport && newAirport->getObjectName() == "Airport" && newAirport != airport &&
                    newAirport->getSize() == SPoint(4, 4) * BLOCKSIZE &&
                    newAirport->baseSpriteSheet().getSize() == UPoint(newAirport->getSize()) &&
                    commander.getCredits() == beforeAirport - airportPlan->cost,
                    "sidebar placement did not build the expanded Airport at the listed price");
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x)
                    require(cityMap->getCell(site + SPoint(x, y))->getGroundObject() == newAirport,
                            "new Airport left a hole in its footprint");

            const auto freePlanes = [&] {
                std::vector<ObjectPtr> planes;
                for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                    for (const auto& [id, object] : group->second)
                        if (const auto aircraft = std::dynamic_pointer_cast<AirUnit>(object);
                            aircraft && aircraft->getOwner() == commander && aircraft->isFreeCityPlane())
                            planes.push_back(object);
                return planes;
            };
            require(freePlanes().empty(), "starting Airport launched a free plane before five minutes");
            keyPress(SDLK_F6);
            frame(6);
            require(freePlanes().empty(), "new Airport launched while paused");
            keyPress(SDLK_F6);
            frame(.04f);
            const auto firstFree = freePlanes();
            const auto freeRunway = newAirport->getPosition() + newAirport->getSize() / (2 * BLOCKSIZE) + SPoint(3, 0);
            require(firstFree.size() == 1 && firstFree.front()->getPosition() == freeRunway &&
                    commander.getCredits() == beforeAirport - airportPlan->cost,
                    "newly placed Airport did not supply its free plane at the building price");
            game.removeObject(firstFree.front()->getObjectID());
            const auto builtTerminal = std::dynamic_pointer_cast<BuilderClass>(newAirport);
            builtTerminal->update(299.f);
            require(freePlanes().empty(), "new Airport replaced a lost plane before its clock expired");
            const auto blocker = commander.placeUnit("Carryall", freeRunway);
            require(bool(blocker), "could not occupy the new Airport runway");
            builtTerminal->update(1.f);
            require(freePlanes().empty(), "free plane launched onto an occupied runway");
            game.removeObject(blocker->getObjectID());
            builtTerminal->update(5.f);
            require(freePlanes().size() == 1, "Airport did not replace a lost plane when the runway cleared");
            for (int tick = 0; tick < 120 && cityMap->getCell(runway)->hasAirUnit(); ++tick)
                frame();
            require(!cityMap->getCell(runway)->hasAirUnit(), "paid airplane did not clear the starting runway");
            terminal->update(300.f);
            require(freePlanes().size() == 2, "starting Airport did not supply its plane after charging");
            for (int tick = 0; tick < 120 && cityMap->getCell(freeRunway)->hasAirUnit(); ++tick)
                frame();
            require(!cityMap->getCell(freeRunway)->hasAirUnit(), "replacement airplane did not clear the runway");
            builtTerminal->update(300.f);
            require(freePlanes().size() == 2, "airports exceeded the house allowance for free planes");

            click(SPoint(114, 12));
            frame(0);
            click(SPoint(screen.x / 2, optionsRow + 9 * 22)); // Share one free plane across the house.
            click(SPoint(screen.x / 2, optionsRow + 10 * 22));
            frame(0);
            require(!game.cityPlaneFreePerAirport() && freePlanes().size() == 2,
                    "switching to the shared allowance disturbed existing planes");
            for (const auto& aircraft : freePlanes())
                game.removeObject(aircraft->getObjectID());
            builtTerminal->update(300.f);
            require(freePlanes().size() == 1, "shared airport failed to launch its free plane");
            game.removeObject(freePlanes().front()->getObjectID());
            terminal->update(299.f);
            require(freePlanes().empty(), "shared launch did not reset the starting Airport clock");
            terminal->update(1.f);
            require(freePlanes().size() == 1, "shared clock did not release a replacement");
            builtTerminal->update(300.f);
            require(freePlanes().size() == 1, "airports exceeded the shared house allowance");

            std::shared_ptr<BuilderClass> hangar;
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto& [id, object] : group->second)
                    if (object->getOwner() == commander && object->getObjectName() == "Hi-Tech")
                        hangar = std::dynamic_pointer_cast<BuilderClass>(object);
            require(bool(hangar), "Ash Quarter lacked a local high-tech factory");
            for (int attempt = 0; attempt < 16 && !hangar->getStatus(STATUS_SELECTED); ++attempt)
                keyPress(SDLK_F);
            frame(0);
            require(hangar->getStatus(STATUS_SELECTED), "factory shortcut did not reach the high-tech factory");
            const auto& aircraftPlans = hangar->unitOptions();
            const auto carryall = std::find_if(aircraftPlans.begin(), aircraftPlans.end(), [](const auto& plan) {
                return plan.unit == "Carryall";
            });
            require(carryall != aircraftPlans.end(), "high-tech factory lacked its Carryall plan");
            const auto base = hangar->getPosition();
            airportView.centerMapOn(base);
            const auto hangarOrigin = airportView.visibleTiles().getPosition();
            const auto rightClickTile = [&](SPoint tile) {
                const auto point = (tile - hangarOrigin) * BLOCKSIZE + SPoint(BLOCKSIZE / 2, 56 + BLOCKSIZE / 2);
                mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, point);
                mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT, point);
            };
            const SPoint rally = base + SPoint(4, 2);
            rightClickTile(rally);
            require(hangar->rallyPoint() == rally && producer->rallyPoint() == groundRally, "map order did not set a per-factory rally");
            keyPress(SDLK_F6);
            rightClickTile(base);
            require(hangar->rallyPoint() == rally, "paused factory accepted a rally order");
            keyPress(SDLK_F6);
            const auto dimensions = hangar->getSize() / BLOCKSIZE;
            std::vector<SPoint> perimeter;
            for (int y = -1; y <= dimensions.y; ++y)
                for (int x = -1; x <= dimensions.x; ++x) {
                    if (x >= 0 && x < dimensions.x && y >= 0 && y < dimensions.y)
                        continue;
                    const SPoint tile = base + SPoint(x, y);
                    if (cityMap->cellExists(tile)) {
                        perimeter.push_back(tile);
                        cityMap->getCell(tile)->setType(Terrain_Mountain);
                    }
                }
            require(!perimeter.empty(), "factory had no perimeter");
            const auto aircraftCount = [&] {
                int count = 0;
                for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                    for (const auto& [id, object] : group->second)
                        if (object->getOwner() == commander && object->getObjectName() == "Carryall")
                            ++count;
                return count;
            };
            const int beforeAircraft = aircraftCount();
            const int beforeOrder = commander.getCredits();
            if (carryall != aircraftPlans.begin())
                scroll(planButton, -static_cast<int>(carryall - aircraftPlans.begin()));
            click(planButton);
            require(hangar->queuedUnit() == &*carryall && commander.getCredits() == beforeOrder - carryall->cost,
                    "SDL sidebar did not accept the Carryall order");
            require(std::abs(carryall->seconds - 15.36f) < .001f, "wrong full-health Carryall build time");
            frame(carryall->seconds / hangar->healthFraction() + .01f);
            require(!hangar->isProducingUnit() && aircraftCount() == beforeAircraft + 1 &&
                    std::any_of(perimeter.begin(), perimeter.end(), [&](SPoint tile) {
                        return cityMap->getCell(tile)->hasAirUnit();
                    }), "produced Carryall did not launch over blocked ground");
            ObjectPtr dispatched;
            for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
                for (const auto& [id, unit] : group->second)
                    if (unit->getOwner() == commander && unit->getObjectName() == "Carryall" &&
                        unit->orderDestination() == rally * BLOCKSIZE + BLOCKSIZE / 2)
                        dispatched = unit;
            require(bool(dispatched), "trained Carryall did not receive the factory destination");
            rightClickTile(base + SPoint(1, 1));
            require(!hangar->rallyPoint(), "right-click on the factory footprint did not clear the rally point");
            for (int tick = 0; tick < 1000 && dispatched->getPosition() != rally; ++tick)
                frame(.04f);
            require(dispatched->getPosition() == rally, "deployed Carryall did not reach its original rally point");
        }
        for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
            if (group->first & OBJECT_STRUCTURE)
                for (const auto& [id, enemy] : group->second)
                    if (enemy->getOwner() != game.LocalPlayer())
                        enemy->destroy();
        game.Update(120.0f);
        require(game.cityMissionOutcome() == SkirmishOutcome::Victory, "city conquest failed");
        dismissBriefing();
        click({550, 83});
    }
    require(active("CityCampaignMenu") && loadCityCheckpoint() == 1 &&
            loadCityProgress().difficulty == CityDifficulty::Medium, "city finale or progress reset failed");
    root->PopState();
    root->PopState();
}

void finishConquestObjective(GameMan& game)
{
    // Exercise every menu transition independently of combat tactics.
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second)
            if (object->getOwner() != game.LocalPlayer() && object->hasAttribute(OBJECT_STRUCTURE))
                object->destroy();
    for (int tick = 0; tick < 1510 && game.getCampaignOutcome() == SkirmishOutcome::Ongoing; ++tick)
        game.Update(.08f);
}

int chooseRegion(HOUSETYPE house, int mission)
{
    int choice = static_cast<int>(house);
    while (!campaignScenario(mission + 1, choice))
        --choice;
    const std::string path = std::string("SCENARIO:REGION") + "AOH"[house] + ".INI";
    eastwood::IniFile regions(ResMan::Instance()->getFile(path));
    std::istringstream entry(regions.getStringValue("GROUP" + std::to_string(mission),
                                                   "REG" + std::to_string(choice + 1)));
    int region, arrow, x, y;
    char comma;
    require(bool(entry >> region >> comma >> arrow >> comma >> x >> comma >> y), "invalid region entry");
    click(SPoint(std::clamp(x, 8, 296) + 8, std::clamp(y, 24, 132) + 5).getScaled());
    return campaignScenario(mission + 1, choice);
}

void checkResumeAndRetry()
{
    auto* app = Application::Instance();
    auto* root = app->RootState();
    auto& game = *GameMan::Instance();
    for (const char* invalid : {"-1 1", "0 23", "1 3 junk", "2 0", "bad"})
    {
        ResMan::Instance()->writeText("CONFIG:campaign.txt", invalid);
        require(!loadCampaignCheckpoint(), "accepted an invalid campaign checkpoint");
    }
    saveCampaignCheckpoint(HOUSE_ORDOS, 9);
    root->PushState(new SingleMenuState());
    frame();
    frame();
    const auto size = Settings::Instance()->GetResolution();
    click(SPoint(size.x / 2, size.y / 2 + 157));
    dismissBriefing();
    require(game.LocalPlayer().getHouse() == HOUSE_ORDOS && game.getCampaignMission() == 4,
            "Continue campaign opened the wrong battle");
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second)
            if (object->getOwner() == game.LocalPlayer() && object->hasAttribute(OBJECT_STRUCTURE))
                object->destroy();
    for (int i = 0; i < 1510 && game.getCampaignOutcome() == SkirmishOutcome::Ongoing; ++i)
        game.Update(.08f);
    require(game.getCampaignOutcome() == SkirmishOutcome::Defeat, "loss was not detected");
    dismissBriefing();
    click({550, 83});
    dismissBriefing();
    auto checkpoint = loadCampaignCheckpoint();
    require(checkpoint && checkpoint->house == HOUSE_ORDOS && checkpoint->scenario == 9 &&
            game.getCampaignOutcome() == SkirmishOutcome::Ongoing, "retry did not restore the mission");
    root->PopState();
    root->PopState();
}

void checkManualHarvestCockpit()
{
    auto& game = *GameMan::Instance();
    require(game.LoadScenario(campaignScenarioPath(HOUSE_ATREIDES, 1), HOUSE_ATREIDES, true, 1),
            "could not load the harvesting campaign");
    require(!game.isCityGame() && game.cityCaption().empty(), "unexpected city HUD in battle");
    const auto initialDigest = matchStateDigest(game);
    require(matchStateDigest(game) == initialDigest, "unstable campaign digest before first tick");
    auto& owner = game.LocalPlayer();
    const SPoint spice(25, 20);
    const SPoint dock(25, 22);
    const SPoint refineryTile(26, 23);
    const auto refinery = owner.placeStructure(INVALID_POS, INVALID_POS, "Refinery", refineryTile);
    require(bool(refinery), "could not set up the campaign refinery");
    const auto harvester = std::dynamic_pointer_cast<Harvester>(owner.placeUnit("Harvester", spice));
    require(harvester && game.GetMap()->getCell(spice)->hasSpice(), "could not set up the harvester on spice");
    harvester->setAngle(DOWN);
    harvester->stop();

    MapWidget view(true);
    view.setSize({320,200});
    view.centerMapOn(spice);
    const auto point = (spice-view.visibleTiles().getPosition())*BLOCKSIZE + BLOCKSIZE / 2;
    require(view.handleButtonDown(SDL_BUTTON_LEFT,point) && view.handleButtonUp(SDL_BUTTON_LEFT,point),
            "could not select the harvester");
    KeyInput cockpit{SDLK_P,SDL_KMOD_NONE}, forward{SDLK_UP,SDL_KMOD_NONE};
    require(view.handleKeyDown(&cockpit) && view.inCockpit(), "P did not enter the harvester cockpit");
    const int credits = owner.getCredits(), reserve = owner.getStoredSpice();
    for (int tick = 0; tick < 25; ++tick)
        game.Update(.04f);
    const int cargo = harvester->cargo();
    require(cargo >= 10 && cargo < Harvester::cargoCapacity && owner.getCredits() == credits,
            "stationary cockpit harvesting did not load partial cargo");

    view.handleKeyDown(&forward);
    for (int tick = 0; tick < 180 && harvester->getPosition() != dock; ++tick) {
        view.updateCamera(.04f);
        game.Update(.04f);
    }
    require(harvester->getPosition() == dock && harvester->cargo() == cargo,
            "driving to the refinery loaded more spice or missed the dock");
    view.handleKeyUp(&forward);
    view.updateCamera(.04f);
    for (int tick = 0; tick < 30; ++tick)
        game.Update(.04f);
    require(harvester->cargo() == 0 && owner.getCredits() == credits + cargo &&
            owner.getStoredSpice() == reserve + cargo,
            "docking did not deliver the cargo to the campaign economy");
    require(view.handleKeyDown(&cockpit) && !view.inCockpit(), "P did not return to the map");
}

void checkAircraftCockpit()
{
    auto& game = *GameMan::Instance();
    require(game.LoadScenario(campaignScenarioPath(HOUSE_ATREIDES, 1), HOUSE_ATREIDES),
            "could not load the campaign for flight");
    auto* map = game.GetMap();
    const auto& owner = game.LocalPlayer();
    const auto ground = std::dynamic_pointer_cast<UnitClass>(owner.createUnit("Trike"));
    require(bool(ground), "could not create the ground control unit");

    SPoint start, blocked;
    for (int y = 1; y + 1 < map->h && blocked == start; ++y) {
        for (int x = 1; x + 2 < map->w; ++x) {
            const SPoint candidate(x,y), destination(x+1,y);
            if (ground->canPass(candidate) && map->getCell(destination)->isMountain()) {
                start = candidate;
                blocked = destination;
                break;
            }
        }
    }
    require(start != blocked && !ground->canPass(blocked), "no mountain blocking the ground unit");
    game.removeObject(ground->getObjectID());

    const auto aircraft = std::dynamic_pointer_cast<UnitClass>(owner.placeUnit("Ornithopter", start));
    require(aircraft && aircraft->canPass(blocked) && !aircraft->canPass({map->w, map->h}),
            "aircraft passability did not follow the map bounds");
    const auto wingman = owner.placeUnit("Carryall", blocked);
    require(wingman && !aircraft->canPass(blocked) && !map->getCell(blocked)->hasAGroundObject(),
            "an aircraft did not reserve its own layer");
    game.removeObject(wingman->getObjectID());
    aircraft->setAngle(RIGHT);
    const auto route = (blocked + SPoint(1,0)) * BLOCKSIZE + BLOCKSIZE / 2;
    require(aircraft->setDestination(route), "aircraft map order failed");

    MapWidget view(true);
    view.setSize({320,200});
    view.centerMapOn(start);
    const auto point = (start-view.visibleTiles().getPosition()) * BLOCKSIZE + BLOCKSIZE / 2;
    require(view.handleButtonDown(SDL_BUTTON_LEFT,point) && view.handleButtonUp(SDL_BUTTON_LEFT,point),
            "aircraft could not be selected on the map");
    KeyInput pilot{SDLK_P,SDL_KMOD_NONE}, forward{SDLK_UP,SDL_KMOD_NONE};
    require(view.handleKeyDown(&pilot) && view.inCockpit(), "P did not enter the aircraft cockpit");
    view.handleKeyDown(&forward);
    for (int tick = 0; tick < 120 && aircraft->getPosition() == start; ++tick) {
        view.updateCamera(.04f);
        game.Update(.04f);
    }
    require(aircraft->getPosition() == blocked && map->getCell(blocked)->isMountain(),
            "cockpit input did not fly over the mountain");
    view.handleKeyUp(&forward);
    require(view.handleKeyDown(&pilot) && !view.inCockpit() && aircraft->orderDestination() == route,
            "leaving the cockpit did not restore the aircraft order");
}

void checkCockpit()
{
    auto& game = *GameMan::Instance();
    require(game.LoadScenario(campaignScenarioPath(HOUSE_ATREIDES, 1), HOUSE_ATREIDES),
            "could not load Atreides 1");
    std::shared_ptr<UnitClass> unit;
    int octant = 0;
    // Pick a real unit and an unobstructed cardinal step on the original map.
    for (auto group = game.getObjectsBegin(); !unit && group != game.getObjectsEnd(); ++group) {
        for (const auto& [id, obj] : group->second) {
            auto candidate = std::dynamic_pointer_cast<UnitClass>(obj);
            if (!candidate || !candidate->canPilot() || candidate->getObjectName() != "Trike") continue;
            for (auto [angle,step] : std::array<std::pair<int,SPoint>,4>{{
                     {RIGHT,{1,0}}, {UP,{0,-1}}, {LEFT,{-1,0}}, {DOWN,{0,1}}}}) {
                if (candidate->canPass(candidate->getPosition()+step)) {
                    unit = candidate;
                    octant = angle;
                    break;
                }
            }
            if (unit) break;
        }
    }
    require(bool(unit), "mission lacks a driveable trike");
    Uint32 key = 255;
    require(SDL_GetSurfaceColorKey(unit->baseSpriteSheet().getSurface(), &key) && key == 0,
            "house recoloring lost the transparent sprite background");
    const auto& sprite = unit->baseSpriteSheet();
    Image sand(sprite.getSize());
    sand.setPalette(sprite.getPalette());
    sand.fillRect(105);
    sprite.blitTo(sand);
    require(sprite.getPixel({0,0}) == 0 && sand.getPixel({0,0}) == 105,
            "transparent corner painted over the terrain");
    for (const char* name : {"Trike","Raider Trike","Harvester","Windtrap","Refinery","Slab1","Slab4",
                             "Quad","Tank","Siege Tank","Devastator","Launcher","Deviator","Sonic Tank",
                             "MCV","Carryall","Frigate","Ornithopter","Soldier","Trooper","Fremen",
                             "Saboteur","Sardaukar","Sandworm","Barracks","Const Yard","Light Fctry",
                             "Heavy Fctry","Hi-Tech","Star Port","WOR","Palace","IX","Radar","Repair",
                             "R-Turret","Turret","Spice Silo","Wall","Concrete"}) {
        const auto art = mentatSilhouette(name);
        require(bool(art), "missing retail Mentat silhouette");
        const auto size = art->getSize();
        int opaque = 0;
        for (int y=0; y<size.y; ++y)
            for (int x=0; x<size.x; ++x)
                opaque += art->getPixel({x,y}) != 0;
        require(opaque > 0 && opaque < size.x*size.y, "invalid Mentat cutout");
    }
    const auto requireVolume = [](const ObjectClass& object) {
        const auto& shape = CockpitGeometry::silhouette(object);
        require(shape.skin.width > 0 && shape.skin.height > 0 &&
                shape.skin.pixels.size() == size_t(shape.skin.width * shape.skin.height) &&
                std::none_of(shape.skin.pixels.begin(),shape.skin.pixels.end(),[](uint8_t x) { return x == 0; }),
                "missing skin or black pixels outside the texture cutout");
        if (const auto art = mentatSilhouette(object.getObjectName())) {
            const auto bounds = art->getSize();
            require(shape.skin.width <= bounds.x && shape.skin.height <= bounds.y &&
                    std::max(shape.skin.width,shape.skin.height) > 40, "Mentat skin was downsampled");
        }
        float volume = 0;
        for (const auto& triangle : shape.triangles) {
            for (const auto& uv : triangle.uv)
                require(uv.u >= 0.f && uv.u <= 1.f && uv.v >= 0.f && uv.v <= 1.f,
                        "skin texture coordinates outside the image");
            const auto [a,b,c] = triangle.points;
            volume += a.x*(b.y*c.z-b.z*c.y) + a.y*(b.z*c.x-b.x*c.z) + a.z*(b.x*c.y-b.y*c.x);
        }
        require(volume > 0.f && shape.scale.x > 0.f && shape.scale.y > 0.f && shape.scale.z > 0.f,
                "missing outward-facing 3D silhouette");
    };
    for (const auto* name : {"InfantryGun","RegularGun","DeviatorRocket","SmallRocket","SmallRocketHeavy",
                            "MediumRocket","LargeRocket","Shell","Sonic"}) {
        WeaponClass shot(unit->getOwner(),name);
        shot.setShooter(unit);
        requireVolume(shot);
        require(CockpitGeometry::lift(shot) > 0.f, "projectile geometry intersects the ground");
    }
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second)
            if (!CockpitGeometry::hasAuthoredModel(*object))
                requireVolume(*object);
    const auto start = unit->getPosition();
    unit->setAngle(octant);
    const auto prior = game.getTacticalPos()*BLOCKSIZE + BLOCKSIZE/2;
    require(unit->setDestination(prior), "route setup failed");

    MapWidget view(true);
    view.setSize({320,200});
    view.centerMapOn(start);
    const auto clickPos = (start-view.visibleTiles().getPosition())*BLOCKSIZE + BLOCKSIZE/2;
    require(view.handleButtonDown(SDL_BUTTON_LEFT,clickPos) && view.handleButtonUp(SDL_BUTTON_LEFT,clickPos),
            "vehicle selection failed");
    KeyInput possess{SDLK_P,SDL_KMOD_NONE}, forward{SDLK_UP,SDL_KMOD_NONE}, fire{SDLK_SPACE,SDL_KMOD_NONE};
    require(view.handleKeyDown(&possess), "P did not enter cockpit");
    Image screen({320,200});
    view.draw(screen,{});
    require(screen.getPixel({155,86}) == COLOUR_WHITE, "missing cockpit reticle");
    view.setSize({640,400});
    Image wide({640,400});
    wide.setPalette(sprite.getPalette());
    view.draw(wide,{});
    require(wide.getPixel({315,172}) == COLOUR_WHITE, "missing scaled cockpit reticle");
    view.setSize({320,200});
    for (int frame = 0; frame < 120 && !unit->hasLoadedWeapon(); ++frame)
        game.Update(.04f);
    require(unit->hasLoadedWeapon(), "Trike weapon did not load for the pause check");
    view.handleKeyDown(&forward);
    view.handleKeyDown(&fire);
    view.updateCamera(.04f);
    view.setOrdersEnabled(false, true);
    view.handleKeyDown(&forward);
    view.handleKeyDown(&fire);
    view.updateCamera(.04f);
    require(view.inCockpit() && unit->hasLoadedWeapon(), "pause lost the Trike or fired");
    view.setOrdersEnabled(true);
    game.Update(.04f);
    require(unit->getPosition() == start && unit->hasLoadedWeapon() && !unit->getStatus(STATUS_MOVING),
            "resuming applied stale cockpit controls");
    view.handleKeyDown(&forward);
    view.handleKeyDown(&fire);
    bool sawProjectile = false;
    for (int i=0; i<120 && (unit->getPosition()==start || !sawProjectile); ++i) {
        view.updateCamera(.04f);
        game.Update(.04f);
        for (auto g = game.getObjectsBegin(); g != game.getObjectsEnd(); ++g)
            if ((g->first & OBJECT_WEAPON) && !g->second.empty()) sawProjectile = true;
    }
    require(unit->getPosition()!=start && sawProjectile, "driving or firing did not reach the battle simulation");
    view.handleKeyUp(&forward);
    view.handleKeyUp(&fire);
    require(view.handleKeyDown(&possess), "P did not release the vehicle");
    require(unit->orderDestination()==prior, "prior route was lost");
    require(game.getObject(unit->getObjectID())==unit, "control transfer replaced the unit");
    require(view.handleKeyDown(&possess), "could not take over a second time");
    view.cancelInput();
    require(unit->orderDestination()==prior, "focus loss did not release control");
    view.setOrdersEnabled(false);
    require(!view.handleKeyDown(&possess), "entered cockpit while orders disabled");

    auto* app = Application::Instance();
    auto* root = app->RootState();
    root->PushState(new SkirmishGameState(HOUSE_ATREIDES, 1));
    frame(0);
    auto* widget = app->RootWidget();
    const auto resolution = Settings::Instance()->GetResolution();
    const auto* map = game.GetMap();
    MapWidget battleView;
    battleView.setSize(UPoint(std::min<int>(resolution.x - 144, map->w * BLOCKSIZE),
                              std::min<int>(resolution.y - 56, map->h * BLOCKSIZE)));
    battleView.setMapPosition(game.getTacticalPos());
    battleView.updateCamera(0);
    const auto viewport = battleView.visibleTiles();
    ObjectPtr scout;
    for (auto group = game.getObjectsBegin(); !scout && group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second) {
            auto candidate = std::dynamic_pointer_cast<UnitClass>(object);
            if (candidate && candidate->canPilot() && viewport.contains(candidate->getPosition())) {
                scout = candidate;
                break;
            }
        }
    require(bool(scout), "battle viewport lacked a pilotable scout");
    click((scout->getPosition() - viewport.getPosition()) * BLOCKSIZE + SPoint(BLOCKSIZE / 2, 56 + BLOCKSIZE / 2));
    require(widget->handleKeyDown(&possess), "battle P did not enter cockpit");
    KeyInput pause{SDLK_F6, SDL_KMOD_NONE};
    require(widget->handleKeyDown(&pause), "battle did not handle F6");
    frame();
    const SPoint reticle(battleView.w / 2 - 5, 56 + int(battleView.h * .43f));
    require(app->Screen().getPixel(reticle) == COLOUR_WHITE, "F6 removed the cockpit view");
    const int sidebarY = 56 + 118 +
        DataCache::Instance()->getGameData("UI_RoundBall")->getImage(HOUSE_ATREIDES)->getSize().y;
    click(SPoint(resolution.x - 72, sidebarY + 10));
    frame();
    require(!widget->handleKeyDown(&possess), "returning to the map resumed the battle");
    require(widget->handleKeyDown(&pause) && widget->handleKeyDown(&possess),
            "returning to the map lost the driver's selection");
    root->PopState();
}

void playHouse(HOUSETYPE house)
{
    auto& game = *GameMan::Instance();
    auto* root = Application::Instance()->RootState();
    root->PushState(new SingleMenuState());
    frame();
    frame();
    const auto resolution = Settings::Instance()->GetResolution();
    click(SPoint(resolution.x / 2, resolution.y / 2 + 91));
    frame();
    click(SPoint(40 + 98 * house, 95).getScaled());
    frame();
    require(active("HouseChoiceInfoMenuState"), "house selection failed");
    click(SPoint(180, 175).getScaled());

    int scenario = 1;
    for (int mission = 1; mission <= 9; ++mission) {
        dismissBriefing();
        const auto checkpoint = loadCampaignCheckpoint();
        require(checkpoint && checkpoint->house == house && checkpoint->scenario == scenario,
                "wrong house or scenario in checkpoint");
        if (mission <= 2)
            harvestQuota(game);
        else
            finishConquestObjective(game);
        require(game.getCampaignOutcome() == SkirmishOutcome::Victory, "mission objective did not finish");
        dismissBriefing();
        click({550, 83});
        if (mission == 4 || mission == 8 || mission == 9)
            watchCutscene();
        if (mission < 9) {
            frame();
            require(active("CampaignRegionMenu"), "missing region selection");
            scenario = chooseRegion(house, mission);
        }
    }
    require(!loadCampaignCheckpoint(), "completed campaign still resumable");
    require(active("SingleMenuState"), "finale did not return to Single Player");
    root->PopState();
}

} // namespace

int main(int argc, char** argv) try
{
    Application::Instance()->Init();
    auto& game = *GameMan::Instance();
    if (argc >= 3 && std::string_view(argv[1]) == "trace") {
        // Destroy the viewport before Application tears down the renderer and SDL,
        // including when an assertion throws during the trace.
        struct TraceCleanup {
            ~TraceCleanup() {
                Application::Destroy();
                Settings::Destroy();
            }
        } cleanup;
        // Godot inherits stdout and may print its banner mid-digest. Keep
        // machine-readable trace records on a separate, non-shared stream.
        const char* path = SDL_getenv("DOON_TEST_TRACE_PATH");
        require(path && *path, "missing private trace path");
        std::ofstream trace(path);
        trace.exceptions(std::ios::failbit | std::ios::badbit);
        const int count = std::stoi(argv[2]);
        require(count == 4096 && (argc == 3 || argc == 103), "invalid trace schedule");
        // Test-only city 1 journal, fixed seed and one tax opcode per tick.
        // Validate the entire input before starting a replay.
        const char* ordersPath = SDL_getenv("DOON_TEST_ORDERS_PATH");
        require(ordersPath && *ordersPath, "missing private orders path");
        const bool recording = argc == 3;
        constexpr std::string_view header = "DLTAX1\n";
        std::string orders(count, '.');
        if (!recording) {
            std::ifstream input(ordersPath, std::ios::binary);
            std::string tag(header.size(), ' ');
            require(input.read(tag.data(), tag.size()) && tag == header &&
                    input.read(orders.data(), count) && input.peek() == std::char_traits<char>::eof() &&
                    !input.bad() && orders.find_first_not_of(".+-") == std::string::npos,
                    "invalid tax order journal");
        }
        int next = 3;
        bool enhanced = false;
        // Both processes must start from the same simulation RNG state.
        // The renderer switch schedule uses its own generator in Python.
        randomEngine.seed(0x444C3330u);
        require(game.LoadScenario(cityCampaignPath(1), HOUSE_ATREIDES, true, 0, true), "trace scenario");
        MapWidget map;
        map.setSize({320,200});
        const auto yard = localYard(game);
        map.centerMapOn(yard->getPosition());
        map.selectLocalStructure(yard->getObjectID());
        require(map.getSelectedBuilder() == yard && yard->getStatus(STATUS_SELECTED),
                "trace fixture did not select the construction yard");
        const auto focus = map.visibleTiles().getPosition();
        const auto shortcut = LiveGraphics::shortcut();
        require(shortcut != SDLK_UNKNOWN && !LiveGraphics::requested(), "invalid initial renderer state");
        const auto* configuredKey = SDL_getenv("DOON_GRAPHICS_KEY");
        if (!configuredKey || !*configuredKey)
            require(shortcut == SDLK_F10, "default graphics shortcut is not F10");
        int selectedTransitions = 0;
        // Exercise the same global SDL event handler as the native application.
        // This trace's map is a separate viewport; the interactive city test
        // separately checks selection in the actual battle root widget.
        const auto sendKey = [&](SDL_EventType type, bool repeat, SDL_Keymod modifiers, bool expected) {
            SDL_Event event{};
            event.type = type;
            event.key.key = shortcut;
            event.key.mod = modifiers;
            event.key.repeat = repeat;
            event.key.down = type == SDL_EVENT_KEY_DOWN;
            require(SDL_PushEvent(&event), "could not send graphics shortcut");
            Application::Instance()->HandleEvents();
            require(LiveGraphics::requested() == expected, "graphics shortcut state mismatch");
        };
        for (int tick = 1; tick <= count; ++tick) {
            // Both traces perform identical city progress I/O. The schedule
            // anchors at 255 and 256 guarantee two opposite transitions.
            const bool checkProgress = tick == 255 || tick == 256;
            const int mission = tick == 255 ? 2 : 3;
            const auto difficulty = tick == 255 ? CityDifficulty::Hard : CityDifficulty::Medium;
            const bool viewBeforeSave = enhanced;
            if (checkProgress) {
                require(LiveGraphics::renderedInView() == viewBeforeSave,
                        "wrong view before city save");
                saveCityCheckpoint(mission, difficulty);
            }
            if (next < argc && tick == std::stoi(argv[next])) {
                const auto before = matchStateDigest(game);
                const auto beforeRng = randomEngine;
                const auto selected = map.getSelectedBuilder();
                const bool selectedBefore = map.hasSelection();
                require(selectedBefore && selected == yard && yard->getStatus(STATUS_SELECTED),
                        "trace fixture lost selection before transition");
                ++selectedTransitions;
                // Modifier chords, auto-repeat and release must not toggle.
                sendKey(SDL_EVENT_KEY_DOWN, false, SDL_KMOD_CTRL, enhanced);
                sendKey(SDL_EVENT_KEY_UP, false, SDL_KMOD_CTRL, enhanced);
                enhanced = !enhanced;
                sendKey(SDL_EVENT_KEY_DOWN, false, SDL_KMOD_NONE, enhanced);
                sendKey(SDL_EVENT_KEY_DOWN, true, SDL_KMOD_NONE, enhanced);
                sendKey(SDL_EVENT_KEY_UP, false, SDL_KMOD_NONE, enhanced);
                ++next;
                // Allow asynchronous rendering to finish without advancing the game.
                const auto deadline = SDL_GetTicks() + 12000;
                do {
                    map.draw(Application::Instance()->Screen(), {});
                    require(LiveGraphics::requested() == enhanced, "unexpected renderer fallback");
                    require(map.hasSelection() == selectedBefore && map.getSelectedBuilder() == selected &&
                            (!selected || selected->getStatus(STATUS_SELECTED)),
                            "renderer transition changed selection");
                    require(map.visibleTiles().getPosition() == focus, "renderer transition moved camera");
                    if (LiveGraphics::renderedInView() == enhanced) break;
                    SDL_Delay(5);
                } while (SDL_GetTicks() < deadline);
                require(LiveGraphics::renderedInView() == enhanced, "renderer transition timed out");
                require(randomEngine == beforeRng, "renderer consumed simulation randomness");
                require(matchStateDigest(game) == before, "presentation changed simulation state");
                trace << "transition " << tick
                          << (LiveGraphics::renderedInView() ? " enhanced" : " classic") << '\n';
            }
            if (checkProgress || tick == 257) {
                // At 257 verify the second save survives a further transition.
                const bool expectedView = argc > 3 ? !viewBeforeSave : false;
                require(enhanced == expectedView && LiveGraphics::renderedInView() == expectedView,
                        "wrong view before city progress reload");
                const auto progress = loadCityProgress();
                require(progress.mission == mission && progress.difficulty == difficulty,
                        "city progress lost or stale after reload");
            }
            const char opcode = recording ? (tick == 10 ? '+' : tick == 62 ? '-' : '.')
                                          : orders[tick - 1];
            if (opcode != '.') {
                require(applyPlayerOrder(game, {OrderKind::Tax, 0, opcode == '+' ? 1 : -1}),
                        "tax order rejected");
                if (recording) orders[tick - 1] = opcode;
            }
            game.Update(.04f);
            const auto beforeDraw = randomEngine;
            const auto beforeDrawDigest = matchStateDigest(game);
            const auto selectedBeforeDraw = map.getSelectedBuilder();
            const bool hadSelection = map.hasSelection();
            map.draw(Application::Instance()->Screen(), {});
            require(randomEngine == beforeDraw, "drawing consumed simulation randomness");
            require(matchStateDigest(game) == beforeDrawDigest, "drawing changed simulation state");
            require(map.hasSelection() == hadSelection && map.getSelectedBuilder() == selectedBeforeDraw &&
                    (!selectedBeforeDraw || selectedBeforeDraw->getStatus(STATUS_SELECTED)),
                    "drawing changed selection");
            require(LiveGraphics::requested() == enhanced, "renderer changed between switches");
            require(map.visibleTiles().getPosition() == focus, "camera moved");
            trace << "digest " << tick << ' ' << matchStateDigest(game) << '\n';
        }
        trace.close();
        require(next == argc && !enhanced, "incomplete switch schedule");
        require(selectedTransitions == argc - 3, "not every switch exercised a selected object");
        if (recording) {
            std::ofstream journal;
            journal.exceptions(std::ios::badbit | std::ios::failbit);
            journal.open(ordersPath, std::ios::binary);
            journal << header << orders;
            journal.close();
        }
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "cockpit") {
        checkManualHarvestCockpit();
        checkAircraftCockpit();
        checkCockpit();
        Application::Destroy();
        Settings::Destroy();
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "city") {
        checkCity();
        Application::Destroy();
        Settings::Destroy();
        return 0;
    }
    checkResumeAndRetry();
    for (HOUSETYPE house : {HOUSE_ATREIDES, HOUSE_ORDOS, HOUSE_HARKONNEN}) {
        for (int scenario = 1; scenario <= 22; ++scenario) {
            require(game.LoadScenario(campaignScenarioPath(house, scenario), house, true, campaignMission(scenario)),
                    "could not load original campaign scenario");
            game.Update(.04f);
        }
        playHouse(house);
    }
    Application::Destroy();
    Settings::Destroy();
    return 0;
} catch (const python::error_already_set&) {
    PyErr_Print();
    return 1;
} catch (const eastwood::Exception& error) {
    std::cerr << error.getLocation() << ": " << error.getMessage() << '\n';
    return 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
