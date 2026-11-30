#include "CampaignCheckpoint.h"
#include "Campaign.h"
#include "ResMan.h"
#include "Log.h"

#include <sstream>

namespace {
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

void saveCampaignCheckpoint(HOUSETYPE house, int scenario)
{
    try {
        ResMan::Instance()->writeText(checkpointPath, std::to_string(house) + " " +
                                     std::to_string(scenario) + "\n");
    } catch (const std::exception& error) {
        LOG(LV_WARNING, "Campaign", "Cannot save campaign checkpoint: %s", error.what());
    }
}

std::string cityCampaignPath(int mission)
{
    return std::string("CITY:campaign/DCITY_M") + (mission < 10 ? "0" : "") +
           std::to_string(mission) + ".INI";
}

int loadCityCheckpoint()
{
    auto* resources = ResMan::Instance();
    try {
        if (resources->exists("CONFIG:city-campaign.txt")) {
            std::istringstream file(resources->readText("CONFIG:city-campaign.txt"));
            int mission = 0;
            if (file >> mission && (file >> std::ws).eof() && mission >= 1 && mission <= 10)
                return mission;
        }
    } catch (const std::exception& error) {
        LOG(LV_WARNING, "City", "Cannot read city campaign progress: %s", error.what());
    }
    return 1;
}

void saveCityCheckpoint(int mission)
{
    try {
        ResMan::Instance()->writeText("CONFIG:city-campaign.txt", std::to_string(mission) + "\n");
    } catch (const std::exception& error) {
        LOG(LV_WARNING, "City", "Cannot save city campaign progress: %s", error.what());
    }
}
