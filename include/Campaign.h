#ifndef DOONLUNACY_CAMPAIGN_H
#define DOONLUNACY_CAMPAIGN_H

#include <array>
#include <string>
#include <string_view>
#include "houses.h"

enum class SkirmishOutcome { Ongoing, Victory, Defeat, Draw };

enum class CityDifficulty { Easiest, Easy, Medium, Hard, Brutal };
inline constexpr std::array cityDifficultyNames{"Easiest", "Easy", "Medium", "Hard", "Brutal"};
inline const char* cityDifficultyName(CityDifficulty difficulty)
{
    return cityDifficultyNames.at(static_cast<size_t>(difficulty));
}
int cityEnemyStrength(CityDifficulty difficulty, std::string_view value, std::string_view easy);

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
