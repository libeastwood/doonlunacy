#include "CityForces.h"
#include <numeric>

size_t CityForces::slot(std::string_view unit)
{
    if (unit == "Raider")
        unit = "Raider Trike";
    return std::find(units.begin(), units.end(), unit) - units.begin();
}

CityForces::Mix CityForces::composition(const Slots& fieldable, const Weights& owned, const Weights& enemy) const
{
    namespace Q = QuantBotStrategy;
    namespace U = UnitMixPolicy;
    const auto& style = Q::profile(choice.mix);
    const auto configured = U::openingMix(tech, U::expandGroups(opening, fieldable), fieldable);
    Weights baseline{};
    std::copy(configured.begin(), configured.end(), baseline.begin());
    if (choice.mix == Q::Mix::Tuned && *std::max_element(tuned.begin(), tuned.end()) > 0)
        baseline = tuned;
    else if (choice.mix == Q::Mix::Bounded) {
        const auto random = Q::randomMix(seed, house, potential);
        std::copy(random.begin(), random.end(), baseline.begin());
    } else {
        const auto prior = style.counter
            ? Q::counterPrior(enemy[7]+enemy[8]+enemy[9], enemy[0]+enemy[1]+enemy[3]+enemy[4]+enemy[5],
                              enemy[2], enemy[6])
            : style.prior;
        baseline = Q::applyPrior(baseline, U::expandGroups(prior, fieldable), style.priorBps, fieldable);
    }
    const auto bounded = Q::bound(baseline, fieldable);
    std::copy(bounded.begin(), bounded.end(), baseline.begin());
    const auto lost = std::accumulate(losses.begin(), losses.end(), int64_t(0));
    if (!lost)
        return bounded;
    Weights scores{};
    for (size_t i = 0; i < units.size(); ++i)
        if (fieldable[i])
            scores[i] = U::performanceScore(reward[i], losses[i], prices[i]);
    scores = U::exploredScores(scores, reward, losses, prices, fieldable);
    const auto fielded = std::accumulate(owned.begin(), owned.end(), int64_t(0));
    return U::allocate(scores, baseline, true, true, lost, fielded * style.holdPercent / 100);
}

const QuantBotStrategy::TempoProfile& CityForces::tempo(float seconds) const
{
    const auto& selected = QuantBotStrategy::profile(choice.tempo);
    return selected.minutes && seconds >= selected.minutes * 60
        ? QuantBotStrategy::profile(QuantBotStrategy::Tempo::Base) : selected;
}

bool CityForces::ready(int unitsReady, int readyValue, int armyValue, float seconds) const
{
    const auto& pace = tempo(seconds);
    const int percent = !launched && pace.openingReadiness ? 100 :
        (pace.readinessPercent ? pace.readinessPercent : 60);
    return unitsReady >= pace.minWaveUnits && readyValue >= pace.minWaveValue &&
           100LL * readyValue >= static_cast<int64_t>(percent) * armyValue;
}
