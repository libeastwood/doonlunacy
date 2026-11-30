#include "states/CampaignRegionMenu.h"

#include <algorithm>
#include <sstream>
#include <eastwood/IniFile.h>
#include "Campaign.h"
#include "GameData.h"
#include "Gfx.h"
#include "ResMan.h"
#include "Settings.h"
#include "gui2/Button.h"
#include "gui2/Frame.h"
#include "gui2/Label.h"

CampaignRegionMenu::CampaignRegionMenu(HOUSETYPE house, int completedMission, std::function<void(int)> select)
{
    auto* cache = DataCache::Instance();
    m_map = cache->getGameData("MapMach")->getImage()->getCopy();
    const Rect area(8, 24, 304, 120);
    m_map->blitFrom(*cache->getGameData("CampaignRegions")->getImage(), area, area.getPosition());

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
            auto* button = new BoringButton(std::to_string(region));
            button->onClick.connect([this, select, scenario] { select(scenario); PopState(); });
            m_backgroundFrame->addChild(button);
            m_regions.push_back({button, SPoint(std::clamp(x, 8, 296), std::clamp(y, 24, 132))});
        }
    }
    auto* label = new Label(m_regions.empty() ? "Next scenario unavailable" : "Choose the next region");
    label->setPosition(SPoint(9, 4).getScaled());
    m_backgroundFrame->addChild(label);
    resize();
}

void CampaignRegionMenu::resize()
{
    MenuBaseState::resize();
    m_backgroundFrame->changeBackground(m_map->getResized(set->GetResolution()));
    for (const auto& region : m_regions) {
        region.button->setSize(SPoint(16, 11).getScaled());
        region.button->setPosition(region.position.getScaled());
    }
}
