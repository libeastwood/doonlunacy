#ifndef DOONLUNACY_CAMPAIGN_H
#define DOONLUNACY_CAMPAIGN_H

#include <string>
#include <string_view>
#include "houses.h"

enum class SkirmishOutcome { Ongoing, Victory, Defeat, Draw };

struct CampaignObjective {
    int finishFlags = 0;
    int victoryFlags = 0;
    int quota = 0;
    float timeoutSeconds = 0;

    SkirmishOutcome evaluate(bool friendlyBase, bool enemyBase, int credits, float seconds) const;
};

bool countsAsCampaignBase(std::string_view name);
int campaignScenario(int mission, int choice);
int campaignMission(int scenario);
std::string campaignScenarioPath(HOUSETYPE house, int scenario);

#endif
