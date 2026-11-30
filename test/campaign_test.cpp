#include "Campaign.h"
#include <cstdlib>
#include <iostream>

namespace {
void check(bool pass, const char* message)
{
    if (!pass) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
}

int main()
{
    check(cityEnemyStrength(CityDifficulty::Easiest, "", "6.8") == 1000, "Easiest exceeds the authored strength");
    check(cityEnemyStrength(CityDifficulty::Easiest, "", "0.6") == 600, "Easiest ignores a weaker Easy");
    check(cityEnemyStrength(CityDifficulty::Easiest, "1.75", "0.6") == 1750, "explicit Easiest override");
    check(cityEnemyStrength(CityDifficulty::Hard, "0.1", "") == 250 &&
          cityEnemyStrength(CityDifficulty::Brutal, "90", "") == 10000, "strength bounds");
    check(cityEnemyStrength(CityDifficulty::Medium, "2.3456", "") == 2346 &&
          cityEnemyStrength(CityDifficulty::Easy, "nan", "") == 1000 &&
          cityEnemyStrength(CityDifficulty::Hard, "3x", "") == 1000, "strength parsing");
    using enum SkirmishOutcome;
    const CampaignObjective harvest{6, 4, 1000};
    check(harvest.evaluate(true, false, 999, 180) == Ongoing, "No enemies is not a quota win");
    check(harvest.evaluate(true, false, 1000, 119) == Ongoing, "Opening grace period");
    check(harvest.evaluate(true, false, 1000, 120) == Victory, "Exact quota wins");
    check(harvest.evaluate(false, true, 999, 120) == Defeat, "Lost yard before quota");
    const CampaignObjective conquest{3, 3};
    check(conquest.evaluate(true, true, 0, 180) == Ongoing, "Both bases standing");
    check(conquest.evaluate(true, false, 0, 180) == Victory, "Only friendly base standing");
    check(conquest.evaluate(false, false, 0, 180) == Defeat, "Both bases lost");
    check(!countsAsCampaignBase("R-Turret") && !countsAsCampaignBase("Wall") &&
          countsAsCampaignBase("Palace"), "Defenses are excluded from the base count");
    int scenarios = 0;
    for (int mission = 1; mission <= 9; ++mission) {
        for (int choice = 0; int scenario = campaignScenario(mission, choice); ++choice) {
            check(campaignMission(scenario) == mission, "Scenario is assigned to the wrong mission");
            ++scenarios;
        }
    }
    check(scenarios == 22 && campaignScenario(8, 2) == 0 && campaignScenario(9, 0) == 22 &&
          campaignScenario(10, 0) == 0, "End of campaign");
}
