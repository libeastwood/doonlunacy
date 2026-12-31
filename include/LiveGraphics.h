#pragma once
#include <SDL3/SDL.h>
#include <cstdint>
#include <vector>

namespace LiveGraphics {
// Camera-relative screen coordinates. No game pointers cross the renderer boundary.
struct Actor {
    uint32_t id;
    int model, facing;
    SDL_Rect bounds;
    int houseColor = -1;
};
using Snapshot = std::vector<Actor>;
bool requested();
bool renderedInView();
void toggle();
void shutdown();
SDL_Keycode shortcut();
void beginView();
bool draw(SDL_Surface* target, const Actor& actor);
void endView();
}
