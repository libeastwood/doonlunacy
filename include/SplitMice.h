#pragma once
#include "PlatformSDL.h"
#include <functional>
#include <memory>

// Wayland normally represents all mice on a seat as one pointer. When two
// readable Linux mouse devices exist, use their relative input in split play.
class SplitMice {
public:
    SplitMice();
    ~SplitMice();
    void poll(bool focused, const std::function<void(const SDL_Event&)>& deliver);
    bool active() const;
private:
    struct Devices;
    std::unique_ptr<Devices> devices;
};
