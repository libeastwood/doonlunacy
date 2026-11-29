#include "IndexedVideo.h"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace doonlunacy::sdl3 {

void presentIndexedFrame(SDL::WindowRef window, const eastwood::Surface& frame)
{
    auto palette = frame.palette();
    auto* pixels = static_cast<uint8_t*>(frame);
    if (frame.bpp() != 8 || frame.width() <= 0 || frame.height() <= 0 ||
        frame.pitch() < frame.width() || !pixels || !palette || palette.size() > 256)
        throw std::invalid_argument("Expected an indexed frame with a palette");

    std::array<SDL::ColorRaw, 256> colors;
    colors.fill({0, 0, 0, 255});
    for (uint16_t index = 0; index < palette.size(); ++index) {
        const auto& color = palette[index];
        colors[index] = {color.r, color.g, color.b, 255};
    }

    SDL::Palette sdlPalette(colors.size());
    sdlPalette.SetColors(colors);
    SDL::Surface indexed({frame.width(), frame.height()}, SDL::PIXELFORMAT_INDEX8,
                         pixels, frame.pitch());
    indexed.SetPalette(sdlPalette);

    presentFrame(window, indexed);
}

SDL::Rect frameViewport(SDL_Point frame, SDL_Point bounds)
{
    const double scale = std::min(static_cast<double>(bounds.x) / frame.x,
                                  static_cast<double>(bounds.y) / frame.y);
    const int width = std::clamp(static_cast<int>(frame.x * scale), 1, bounds.x);
    const int height = std::clamp(static_cast<int>(frame.y * scale), 1, bounds.y);
    return {(bounds.x - width) / 2, (bounds.y - height) / 2, width, height};
}

void presentFrame(SDL::WindowRef window, SDL::SurfaceRef frame)
{
    auto display = window.GetSurface();
    const auto viewport = frameViewport({frame.GetWidth(), frame.GetHeight()},
                                        {display.GetWidth(), display.GetHeight()});
    display.Fill(display.MapRGB(0, 0, 0));
    display.BlitScaled(frame, {}, viewport, SDL::SCALEMODE_NEAREST);
    window.UpdateSurface();
}

}
