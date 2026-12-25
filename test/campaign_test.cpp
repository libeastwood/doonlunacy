#include "Campaign.h"
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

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

    // Additional campaign regression checks
    check(std::string_view(cityDifficultyName(CityDifficulty::Easiest)) == "Easiest" &&
          std::string_view(cityDifficultyName(CityDifficulty::Easy)) == "Easy" &&
          std::string_view(cityDifficultyName(CityDifficulty::Medium)) == "Medium" &&
          std::string_view(cityDifficultyName(CityDifficulty::Hard)) == "Hard" &&
          std::string_view(cityDifficultyName(CityDifficulty::Brutal)) == "Brutal",
          "difficulty names");
    check(cityEnemyStrength(CityDifficulty::Easiest, "", "") == 1000 &&
          cityEnemyStrength(CityDifficulty::Hard, "-2.0", "") == 250 &&
          cityEnemyStrength(CityDifficulty::Medium, "inf", "") == 1000 &&
          cityEnemyStrength(CityDifficulty::Medium, "-inf", "") == 1000 &&
          cityEnemyStrength(CityDifficulty::Easy, "2.5", "") == 2500,
          "extended strength bounds");

    check(!countsAsCampaignBase("Wall") && !countsAsCampaignBase("Turret") &&
          !countsAsCampaignBase("Slab1") && !countsAsCampaignBase("Slab4") &&
          countsAsCampaignBase("Construction Yard") && countsAsCampaignBase("Refinery") &&
          countsAsCampaignBase("Windtrap"),
          "campaign base classification");

    check(conquest.evaluate(false, true, 0, 180) == Defeat, "Friendly base lost");
    const CampaignObjective timed{1 | 8, 1 | 8, 0, 300.0f};
    check(timed.evaluate(true, true, 0, 119.0f) == Ongoing &&
          timed.evaluate(true, true, 0, 299.0f) == Ongoing &&
          timed.evaluate(true, false, 0, 250.0f) == Victory &&
          timed.evaluate(true, true, 0, 300.0f) == Defeat,
          "timed mission objective evaluation");

    constexpr std::array expectedChoices{1, 3, 3, 3, 3, 3, 3, 2, 1};
    for (int mission = 1; mission <= 9; ++mission) {
        int count = 0;
        while (campaignScenario(mission, count) != 0)
            ++count;
        check(count == expectedChoices[mission - 1], "unexpected mission choice count");
    }
    check(campaignScenario(0, 0) == 0 && campaignScenario(1, -1) == 0 &&
          campaignMission(0) == 0 && campaignMission(23) == 0 && campaignMission(-1) == 0,
          "campaign boundary indices");
    check(campaignScenarioPath(HOUSE_ATREIDES, 1) == "SCENARIO:SCENA001.INI" &&
          campaignScenarioPath(HOUSE_ORDOS, 12) == "SCENARIO:SCENO012.INI" &&
          campaignScenarioPath(HOUSE_HARKONNEN, 22) == "SCENARIO:SCENH022.INI",
          "campaign scenario INI paths");
}
