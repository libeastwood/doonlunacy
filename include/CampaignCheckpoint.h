#ifndef DOONLUNACY_CAMPAIGNCHECKPOINT_H
#define DOONLUNACY_CAMPAIGNCHECKPOINT_H

#include <optional>
#include <string>
#include "Campaign.h"

struct CampaignCheckpoint {
    HOUSETYPE house;
    int scenario;
};

std::optional<CampaignCheckpoint> loadCampaignCheckpoint();
std::string cityCampaignPath(int mission);
struct CityCheckpoint {
    int mission = 1;
    CityDifficulty difficulty = CityDifficulty::Easiest;
};
enum class CityCampaignSlot { SinglePlayer, Cooperative };
CityCheckpoint loadCityProgress(CityCampaignSlot slot = CityCampaignSlot::SinglePlayer);
inline int loadCityCheckpoint() { return loadCityProgress().mission; }
void saveCityCheckpoint(int mission, CityDifficulty difficulty = CityDifficulty::Easiest,
                        CityCampaignSlot slot = CityCampaignSlot::SinglePlayer);
bool saveCampaignCheckpoint(HOUSETYPE house, int scenario);
#endif
