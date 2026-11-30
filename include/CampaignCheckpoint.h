#ifndef DOONLUNACY_CAMPAIGNCHECKPOINT_H
#define DOONLUNACY_CAMPAIGNCHECKPOINT_H

#include <optional>
#include "houses.h"

struct CampaignCheckpoint {
    HOUSETYPE house;
    int scenario;
};

std::optional<CampaignCheckpoint> loadCampaignCheckpoint();
void saveCampaignCheckpoint(HOUSETYPE house, int scenario);
#endif
