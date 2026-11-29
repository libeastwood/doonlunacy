#ifndef DOONLUNACY_INDEXED_VIDEO_H
#define DOONLUNACY_INDEXED_VIDEO_H

#include <SDL3pp/SDL3pp_video.h>
#include <eastwood/Surface.h>

namespace doonlunacy::sdl3 {

SDL::Rect frameViewport(SDL_Point frame, SDL_Point bounds);
void presentFrame(SDL::WindowRef window, SDL::SurfaceRef frame);
void presentIndexedFrame(SDL::WindowRef window, const eastwood::Surface& frame);

}

#endif
