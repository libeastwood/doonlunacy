#include "Campaign.h"
#include <array>
#include <cstdio>

namespace {
// Mission numbers index Mentat texts. Scenario numbers index alternate maps.
constexpr std::array firstScenario{1, 2, 5, 8, 11, 14, 17, 20, 22, 23};
constexpr int enemyBaseGone = 1;
constexpr int ownBaseGone = 2;
constexpr int quotaReached = 4;
constexpr int timeExpired = 8;
}

bool countsAsCampaignBase(std::string_view name)
{
    return name != "Wall" && name != "Turret" && name != "R-Turret" &&
           name != "Slab1" && name != "Slab4";
}

SkirmishOutcome CampaignObjective::evaluate(bool friendlyBase, bool enemyBase, int credits, float seconds) const
{
    // Dune II gives the player two minutes to establish a base.
    if (seconds < 120)
        return SkirmishOutcome::Ongoing;

    const bool funded = quota > 0 && credits >= quota;
    const bool expired = timeoutSeconds > 0 && seconds >= timeoutSeconds;
    const bool finished = ((finishFlags & enemyBaseGone) && !enemyBase) ||
                          ((finishFlags & ownBaseGone) && !friendlyBase) ||
                          ((finishFlags & quotaReached) && funded) ||
                          ((finishFlags & timeExpired) && expired);
    if (!finished)
        return SkirmishOutcome::Ongoing;

    // WinFlags select terminal events. LoseFlags describes the winning state.
    const bool baseVictory = (victoryFlags & (enemyBaseGone | ownBaseGone)) &&
                             (!(victoryFlags & enemyBaseGone) || !enemyBase) &&
                             (!(victoryFlags & ownBaseGone) || friendlyBase);
    const bool won = baseVictory || ((victoryFlags & quotaReached) && funded) ||
                     ((victoryFlags & timeExpired) && !expired);
    return won ? SkirmishOutcome::Victory : SkirmishOutcome::Defeat;
}

int campaignScenario(int mission, int choice)
{
    if (mission < 1 || mission > 9 || choice < 0 ||
        choice >= firstScenario[mission] - firstScenario[mission - 1])
        return 0;
    return firstScenario[mission - 1] + choice;
}

int campaignMission(int scenario)
{
    for (int mission = 1; mission <= 9; ++mission)
        if (scenario >= firstScenario[mission - 1] && scenario < firstScenario[mission])
            return mission;
    return 0;
}

std::string campaignScenarioPath(HOUSETYPE house, int scenario)
{
    static constexpr char codes[] = "AOHSFM";
    char path[40];
    std::snprintf(path, sizeof(path), "SCENARIO:SCEN%c%03d.INI", codes[house], scenario);
    return path;
}
