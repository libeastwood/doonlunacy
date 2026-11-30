#include "CampaignRegions.h"
#include "Campaign.h"
#include "ResMan.h"
#include <eastwood/IniFile.h>
#include <sstream>

std::vector<CampaignRegion> nextCampaignRegions(HOUSETYPE house, int completedMission)
{
    std::vector<CampaignRegion> result;
    if (house < HOUSE_ATREIDES || house > HOUSE_HARKONNEN || !campaignScenario(completedMission + 1, 0))
        return result;
    auto* resources = ResMan::Instance();
    const auto path = std::string("SCENARIO:REGION") + "AOH"[house] + ".INI";
    if (resources->exists(path)) {
        eastwood::IniFile regions(resources->getFile(path));
        const auto group = "GROUP" + std::to_string(completedMission);
        for (int choice = 0; int scenario = campaignScenario(completedMission + 1, choice); ++choice) {
            std::istringstream row(regions.getStringValue(group, "REG" + std::to_string(choice + 1)));
            int region, arrow, x, y;
            char comma;
            if (!(row >> region >> comma) || comma != ',' || !(row >> arrow >> comma) || comma != ',' ||
                !(row >> x >> comma) || comma != ',' || !(row >> y) ||
                !resources->exists(campaignScenarioPath(house, scenario)))
                continue;
            result.push_back({region, scenario, x, y});
        }
    }
    return result;
}
