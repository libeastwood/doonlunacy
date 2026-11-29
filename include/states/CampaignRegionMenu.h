#ifndef DOONLUNACY_CAMPAIGNREGIONMENU_H
#define DOONLUNACY_CAMPAIGNREGIONMENU_H

#include "states/MenuBase.h"
#include "houses.h"
#include "Point.h"
#include <functional>
#include <vector>

class BoringButton;
class CampaignRegionMenu : public MenuBaseState
{
public:
    CampaignRegionMenu(HOUSETYPE house, int completedMission, std::function<void(int)> select);
    const char* GetName() override { return "CampaignRegionMenu"; }

protected:
    void resize() override;

private:
    struct RegionButton {
        BoringButton* button;
        SPoint position;
    };
    std::vector<RegionButton> m_regions;
    ImagePtr m_map;
};
#endif
