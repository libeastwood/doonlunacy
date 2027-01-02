#pragma once

#include <algorithm>
#include <cstdint>

namespace doonlunacy {

// SDL_GetTicks is 64-bit. Browser suspension must not advance the battle by
// minutes in one frame, nor catch up with an artificial burst of ticks.
class ApplicationFrameClock {
public:
    void start(std::uint64_t now) noexcept { previous = now; }
    [[nodiscard]] float advance(std::uint64_t now, bool browser) noexcept {
        auto elapsed = now >= previous ? now - previous : 0;
        previous = now;
        if (browser) elapsed = std::min<std::uint64_t>(elapsed, 100);
        return float(elapsed) / 1000.0f;
    }
    [[nodiscard]] unsigned delay(std::uint64_t now) const noexcept {
        const auto elapsed = now >= previous ? now - previous : 0;
        return elapsed < 40 ? unsigned(40 - elapsed) : 0;
    }
private:
    std::uint64_t previous = 0;
};

}
