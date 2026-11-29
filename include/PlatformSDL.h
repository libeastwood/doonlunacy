#ifndef DOONLUNACY_PLATFORM_SDL_H
#define DOONLUNACY_PLATFORM_SDL_H

#ifdef DOONLUNACY_USE_SDL3PP
#include <SDL3/SDL.h>

inline uint32_t swapLittleEndian32(uint32_t value) { return SDL_Swap32LE(value); }

struct KeyInput {
    SDL_Keycode sym;
    SDL_Keymod mod;
};

using KeyModifiers = SDL_Keymod;
constexpr auto PrintScreenKey = SDLK_PRINTSCREEN;
constexpr auto KeyModShift = SDL_KMOD_SHIFT;
constexpr auto KeyModCtrl = SDL_KMOD_CTRL;
#else
#include <SDL.h>

inline uint32_t swapLittleEndian32(uint32_t value) { return SDL_SwapLE32(value); }

using KeyInput = SDL_keysym;
using KeyModifiers = SDLMod;
constexpr auto PrintScreenKey = SDLK_PRINT;
constexpr auto KeyModShift = KMOD_SHIFT;
constexpr auto KeyModCtrl = KMOD_CTRL;
#endif

#endif
