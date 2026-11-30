#ifndef DOONLUNACY_CITYFORCES_H
#define DOONLUNACY_CITYFORCES_H

#include "players/QuantBotStrategy.h"
#include <string_view>

struct CityForces {
    using Weights = UnitMixPolicy::Weights;
    using Slots = UnitMixPolicy::Slots;
    using Mix = UnitMixPolicy::Mix;
    static constexpr std::array<std::string_view, UnitMixPolicy::kSlots> units{
        "Tank", "Siege Tank", "Launcher", "Devastator", "Sonic Tank", "Deviator",
        "Ornithopter", "Trike", "Raider Trike", "Quad"
    };
    static size_t slot(std::string_view unit);
    uint32_t seed = 0;
    int house = 0, tech = 0;
    QuantBotStrategy::Choice choice;
    UnitMixPolicy::GroupWeights opening{};
    Weights tuned{}, prices{}, reward{}, losses{};
    Slots potential{};
    bool launched = false;

    Mix composition(const Slots& fieldable, const Weights& owned, const Weights& enemy) const;
    const QuantBotStrategy::TempoProfile& tempo(float seconds) const;
    bool ready(int unitsReady, int readyValue, int armyValue, float seconds) const;
};

#endif
