#include "CampaignCheckpoint.h"
#include "Campaign.h"
#include "ResMan.h"
#include "Log.h"

#include <sstream>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EM_JS(void, persistCampaignCheckpoint, (), {
    try { globalThis.DoonPersistCheckpoint?.().catch(error => console.error("Checkpoint persistence failed", error)); }
    catch (_) {}
});
#endif

namespace {
const char* cityProgressPath(CityCampaignSlot slot)
{
    return slot == CityCampaignSlot::Cooperative ? "CONFIG:city-coop.txt" : "CONFIG:city-campaign.txt";
}

constexpr const char* checkpointPath = "CONFIG:campaign.txt";
}

std::optional<CampaignCheckpoint> loadCampaignCheckpoint()
{
    auto* resources = ResMan::Instance();
    try {
        if (!resources->exists(checkpointPath))
            return {};
        std::istringstream input(resources->readText(checkpointPath));
        int house, scenario;
        if (input >> house >> scenario && (input >> std::ws).eof() &&
            house >= HOUSE_ATREIDES && house <= HOUSE_HARKONNEN && campaignMission(scenario)) {
            auto owner = static_cast<HOUSETYPE>(house);
            if (resources->exists(campaignScenarioPath(owner, scenario)))
                return CampaignCheckpoint{owner, scenario};
        }
    } catch (const std::exception& error) {
        LOG(LV_WARNING, "Campaign", "Cannot read campaign checkpoint: %s", error.what());
    }
    return {};
}

bool saveCampaignCheckpoint(HOUSETYPE house, int scenario)
{
    try {
        ResMan::Instance()->writeText(checkpointPath, std::to_string(house) + " " +
                                     std::to_string(scenario) + "\n");
#ifdef __EMSCRIPTEN__
        persistCampaignCheckpoint();
#endif
        return true;
    } catch (const std::exception& error) {
        LOG(LV_WARNING, "Campaign", "Cannot save campaign checkpoint: %s", error.what());
        return false;
    }
}

std::string cityCampaignPath(int mission)
{
    return std::string("CITY:campaign/DCITY_M") + (mission < 10 ? "0" : "") +
           std::to_string(mission) + ".INI";
}

CityCheckpoint loadCityProgress(CityCampaignSlot slot)
{
    auto* resources = ResMan::Instance();
    try {
        if (resources->exists(cityProgressPath(slot))) {
            std::istringstream file(resources->readText(cityProgressPath(slot)));
            CityCheckpoint progress;
            if (!(file >> progress.mission) || progress.mission < 1 || progress.mission > 10)
                return {};
            if ((file >> std::ws).eof())
                return progress;
            std::string name;
            if (file >> name && (file >> std::ws).eof()) {
                for (size_t i = 0; i < cityDifficultyNames.size(); ++i)
                    if (cityDifficultyNames[i] == name)
                        return {progress.mission, static_cast<CityDifficulty>(i)};
            }
        }
    } catch (const std::exception& error) {
        LOG(LV_WARNING, "City", "Cannot read city campaign progress: %s", error.what());
    }
    return {};
}

void saveCityCheckpoint(int mission, CityDifficulty difficulty, CityCampaignSlot slot)
{
    try {
        ResMan::Instance()->writeText(cityProgressPath(slot), std::to_string(mission) + " " +
                                     cityDifficultyName(difficulty) + "\n");
    } catch (const std::exception& error) {
        LOG(LV_WARNING, "City", "Cannot save city campaign progress: %s", error.what());
    }
}
