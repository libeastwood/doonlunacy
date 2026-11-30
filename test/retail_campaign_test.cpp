#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <eastwood/Exception.h>
#include <eastwood/IniFile.h>

#include "Application.h"
#include "CampaignCheckpoint.h"
#include "GameMan.h"
#include "ResMan.h"
#include "Settings.h"
#include "objects/BuilderClass.h"
#include "states/SingleMenu.h"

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
            widget->handleButtonUp(SDL_BUTTON_LEFT, point), "unhandled campaign menu click");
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

void harvestQuota(GameMan& game)
{
    auto& player = game.LocalPlayer();
    std::shared_ptr<BuilderClass> yard;
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto& [id, object] : group->second)
            if (object->getOwner() == player && object->getObjectName() == "Const Yard")
                yard = std::dynamic_pointer_cast<BuilderClass>(object);
    require(yard && !yard->constructionOptions().empty(), "missing construction yard");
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

int main() try
{
    Application::Instance()->Init();
    auto& game = *GameMan::Instance();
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
} catch (const eastwood::Exception& error) {
    std::cerr << error.getLocation() << ": " << error.getMessage() << '\n';
    return 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
