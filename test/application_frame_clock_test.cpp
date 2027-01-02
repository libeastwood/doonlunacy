#include "ApplicationFrameClock.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

int main()
{
    doonlunacy::ApplicationFrameClock clock;
    unsigned checks = 0;
    auto require = [&](bool pass) {
        ++checks;
        if (!pass) { std::cerr << "frame clock check " << checks << " failed\n"; std::exit(1); }
    };
    auto near = [](float a, float b) { return std::abs(a-b) < .00001f; };
    constexpr std::uint64_t start = (1ull << 32) - 20;
    clock.start(start);
    require(clock.delay(start) == 40);
    require(clock.delay(start + 15) == 25);
    require(clock.delay(start + 40) == 0);
    require(near(clock.advance(start + 40, false), .04f));
    require(near(clock.advance(start + 240, false), .2f));
    require(near(clock.advance(start + 280, true), .04f));
    require(near(clock.advance(start + 600280, true), .1f));
    require(near(clock.advance(start + 600320, true), .04f));
    require(near(clock.advance(start + 600310, true), 0.f));
    require(near(clock.advance(start + 600350, true), .04f));
    for (int i = 1; i <= 100; ++i)
        require(near(clock.advance(start + 600350 + 40*i, true), .04f));
    std::cout << "Application frame clock: " << checks << " checks, 0 failures\n";
}
