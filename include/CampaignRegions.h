#pragma once

#include "houses.h"
#include <vector>

struct CampaignRegion {
    int number, scenario, x, y;
};

std::vector<CampaignRegion> nextCampaignRegions(HOUSETYPE house, int completedMission);
