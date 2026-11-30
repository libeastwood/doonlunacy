#include "states/CampaignRegionMenu.h"

#include <algorithm>
#include "CampaignRegions.h"
#include "GameData.h"
#include "Gfx.h"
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

    for (const auto &region : nextCampaignRegions(house, completedMission)) {
        auto* button = new BoringButton(std::to_string(region.number));
        button->onClick.connect([this, select, scenario = region.scenario] { select(scenario); PopState(); });
        m_backgroundFrame->addChild(button);
        m_regions.push_back({button, SPoint(std::clamp(region.x, 8, 296), std::clamp(region.y, 24, 132))});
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
