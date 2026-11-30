#include "CityForces.h"

#include <iostream>
#include <numeric>
#include <stdexcept>

void require(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

int main() try
{
    CityForces bot;
    bot.tech = 8;
    bot.potential[0] = bot.potential[1] = bot.potential[2] = bot.potential[9] = true;
    bot.prices = {300, 600, 450, 800, 600, 750, 600, 150, 150, 200};
    bot.tuned = {14, 16, 15, 22, 0, 0, 0, 0, 0, 33};
    bot.choice = {QuantBotStrategy::Mix::Tuned, QuantBotStrategy::Tempo::Swarm};
    const CityForces::Weights empty{};
    auto opening = bot.composition(bot.potential, empty, empty);
    require(QuantBotStrategy::withinBounds(opening, bot.potential), "unavailable starting unit");
    auto suppliers = bot.potential;
    suppliers[9] = false;
    require(bot.composition(suppliers, empty, empty)[9] == 0, "plan requires a missing supplier");
    bot.losses[9] = 20000;
    bot.reward[2] = 100000;
    require(bot.composition(bot.potential, empty, empty)[2] > opening[2], "combat losses did not change orders");
    require(!bot.ready(3, 2500, 2500, 0), "undersized wave");
    require(!bot.ready(4, 2000, 5000, 0), "opening left before assembling");
    bot.launched = true;
    require(bot.ready(4, 2000, 5000, 0), "Swarm follow-up never departed");
    bot.choice.tempo = QuantBotStrategy::Tempo::Rush;
    require(bot.tempo(1199).lightFirst && !bot.tempo(1200).lightFirst, "rush did not expire");
    bot.choice.mix = QuantBotStrategy::Mix::Bounded;
    bot.seed = 4711;
    bot.losses = {};
    require(bot.composition(bot.potential, empty, empty) == bot.composition(bot.potential, empty, empty),
            "seeded mix changed between decisions");
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
