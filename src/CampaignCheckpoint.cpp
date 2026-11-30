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
