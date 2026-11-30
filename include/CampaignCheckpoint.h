#ifndef DOONLUNACY_CAMPAIGNCHECKPOINT_H
#define DOONLUNACY_CAMPAIGNCHECKPOINT_H

#include <optional>
#include <string>
#include "houses.h"

struct CampaignCheckpoint {
    HOUSETYPE house;
    int scenario;
};

std::optional<CampaignCheckpoint> loadCampaignCheckpoint();
std::string cityCampaignPath(int mission);
int loadCityCheckpoint();
void saveCityCheckpoint(int mission);
void saveCampaignCheckpoint(HOUSETYPE house, int scenario);
#endif
