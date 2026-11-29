#include "IndexedVideo.h"
#include "sdl3/Surface.h"

#include <SDL3pp/SDL3pp_init.h>
#include <SDL3pp/SDL3pp_main.h>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {

void expectColor(SDL::SurfaceRef surface, SDL::Point pixel, SDL::Color expected)
{
    const auto color = surface.ReadPixel(pixel);
    if (color.r != expected.r || color.g != expected.g || color.b != expected.b)
        throw std::runtime_error("Wrong color in the presented frame");
}

}

int main(int, char**)
{
    try {
        std::atexit(SDL::Quit);
        SDL::Init(SDL::INIT_VIDEO);
        SDL::Window window("Indexed video test", {6, 6}, SDL::WINDOW_RESIZABLE);
        eastwood::Palette colors(3);
        colors[1] = {255, 0, 0, 0};
        colors[2] = {0, 0, 255, 0};
        eastwood::Surface frame(3, 2, 8, colors);
        auto* pixels = static_cast<uint8_t*>(frame);
        pixels[0] = pixels[1] = pixels[2] = 1;
        pixels[3] = pixels[4] = pixels[5] = 2;

        doonlunacy::sdl3::presentIndexedFrame(window, frame);
        {
            auto display = window.GetSurface();
            expectColor(display, {5, 0}, {0, 0, 0, 255});
            expectColor(display, {5, 2}, {255, 0, 0, 255});
            expectColor(display, {5, 3}, {0, 0, 255, 255});
            expectColor(display, {5, 5}, {0, 0, 0, 255});
        }

        window.SetSize({9, 6});
        window.Sync();
        colors[2] = {0, 255, 0, 0};
        const eastwood::Surface recolored(3, 2, 8, colors);
        auto* recoloredPixels = static_cast<uint8_t*>(recolored);
        std::fill_n(recoloredPixels, 6, 2);
        const doonlunacy::sdl::Surface gameFrame(recolored);
        doonlunacy::sdl3::presentFrame(window, static_cast<SDL_Surface*>(gameFrame));
        auto display = window.GetSurface();
        expectColor(display, {8, 5}, {0, 255, 0, 255});
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
