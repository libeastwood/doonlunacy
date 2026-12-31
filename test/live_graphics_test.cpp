#include "LiveGraphics.h"
#include "LiveModel.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;
void check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

// Exercise the process boundary without a display or game assets.
int helper(fs::path directory)
{
    for (int i = 0; i < 5000; ++i) {
        if (fs::exists(directory / "request")) {
            if (SDL_getenv("DOON_TEST_BAD_FRAME")) {
                std::ofstream(directory / "writing.png") << "bad";
            } else {
                SDL_Surface* atlas = SDL_CreateSurface(1024,64,SDL_PIXELFORMAT_RGBA32);
                check(atlas, "atlas allocation");
                SDL_FillSurfaceRect(atlas, nullptr, 0);
                SDL_Rect left{0,0,32,64};
                if (!SDL_getenv("DOON_TEST_EMPTY_FRAME"))
                    SDL_FillSurfaceRect(atlas, &left, SDL_MapSurfaceRGBA(atlas,255,0,0,255));
                check(SDL_SavePNG(atlas, (directory/"writing.png").string().c_str()), "PNG write");
                SDL_DestroySurface(atlas);
            }
            fs::remove(directory/"request");
            fs::rename(directory/"writing.png", directory/"ready.png");
        }
        SDL_Delay(2);
    }
    return 1;
}

int main(int argc, char** argv) try
{
    const bool real = argc == 3 && std::string_view(argv[1]) == "--godot";
    if (argc > 1 && std::string_view(argv[1]) == "--path") return helper(argv[argc-1]);
    for (const char* name : {"F5", "F6", "F11", "Space", "Left", "1", "P", "X", ".", "invalid_key"}) {
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "DOON_GRAPHICS_KEY", name, true);
        check(LiveGraphics::shortcut() == SDLK_F10, "graphics binding intercepted a game key");
    }
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "DOON_GRAPHICS_KEY", "F9", true);
    check(LiveGraphics::shortcut() == SDLK_F9, "free graphics key unavailable");
    auto* screen = SDL_CreateSurface(32,32,SDL_PIXELFORMAT_INDEX8);
    check(screen, "screen allocation");
    auto* palette = SDL_CreateSurfacePalette(screen);
    SDL_Color colors[] = {{0,0,0,255},{255,0,0,255}};
    check(SDL_SetPaletteColors(palette, colors, 0, 2), "palette");
    auto draw = [&](uint32_t id, int facing) {
        LiveGraphics::beginView();
        bool ok = LiveGraphics::draw(screen, {id,0,facing,{0,0,32,32}});
        LiveGraphics::endView();
        return ok;
    };
    if (real) {
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"DOON_GODOT",argv[2],true);
        // Use a distinct background index so dark and cool shades also count.
        SDL_Color ramp[256];
        for (int i = 0; i < 256; ++i) {
            const auto level = static_cast<Uint8>(i);
            ramp[i] = {level, level, level, 255};
        }
        check(SDL_SetPaletteColors(palette, ramp, 0, 256), "grayscale palette");
        // Exercise a real process restart on every return to enhanced mode.
        for (int cycle = 0; cycle < 50; ++cycle) {
            LiveGraphics::toggle();
            for (int model=0; model<(cycle == 0 ? LiveGraphics::ModelLimit : 4); ++model) {
                bool ready = false;
                SDL_FillSurfaceRect(screen,nullptr,255);
                for (int i=0; i<1000 && LiveGraphics::requested() && !ready; ++i) {
                    LiveGraphics::beginView();
                    ready = LiveGraphics::draw(screen, {42,model,cycle%8,{0,0,32,32}});
                    LiveGraphics::endView();
                    SDL_Delay(5);
                }
                check(LiveGraphics::renderedInView() == (model < LiveGraphics::modelCount),
                      "terrain cannot stand in for a rendered actor");
                int changed = 0;
                for (int y=0; y<32; ++y) for (int x=0; x<32; ++x)
                    changed += static_cast<Uint8*>(screen->pixels)[y*screen->pitch+x] != 255;
                std::cout << "model " << model << " indexed pixels " << changed << std::endl;
                check(ready && changed>20 && changed<1024, "Godot returned no visible model");
            }
            LiveGraphics::toggle();
            check(!LiveGraphics::requested() && !draw(42, 0) && !LiveGraphics::renderedInView(),
                  "classic mode retained a live pose");
        }
        std::cout << "100 renderer transitions verified" << std::endl;
        LiveGraphics::shutdown();
        SDL_DestroySurface(screen);
        return 0;
    }
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"DOON_GODOT","/missing/doon-godot",true);
    LiveGraphics::toggle();
    check(!draw(1,0), "missing renderer replaced classic");
    LiveGraphics::shutdown();
#ifdef __linux__
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"DOON_GODOT",argv[0],true);
    for (int mode : {0, 1, 2, 0}) {
        SDL_unsetenv_unsafe("DOON_TEST_BAD_FRAME");
        SDL_unsetenv_unsafe("DOON_TEST_EMPTY_FRAME");
        if (mode == 1) SDL_setenv_unsafe("DOON_TEST_BAD_FRAME","1",1);
        if (mode == 2) SDL_setenv_unsafe("DOON_TEST_EMPTY_FRAME","1",1);
        LiveGraphics::toggle();
        SDL_FillSurfaceRect(screen,nullptr,0);
        bool rendered = false;
        for (int i=0; i<500 && LiveGraphics::requested() && !rendered; ++i) {
            rendered = draw(2,0);
            SDL_Delay(5);
        }
        const auto* pixels = static_cast<const Uint8*>(screen->pixels);
        if (mode != 0) {
            check(!rendered && !LiveGraphics::requested() && pixels[1]==0, "bad frame fallback");
        } else {
            check(rendered && pixels[1]==1 && pixels[31]==0, "indexed transparency");
            check(!draw(3,1) && draw(2,0), "second view invalidated first pose");
            bool second = false;
            for (int i=0; i<500 && !second; ++i) {
                SDL_Delay(5);
                second = draw(3,1);
            }
            check(second && draw(2,0) && draw(3,1), "split views lost cached poses");
        }
        LiveGraphics::shutdown();
    }
#endif
    SDL_DestroySurface(screen);
    return 0;
} catch(const std::exception& e) {
    LiveGraphics::shutdown();
    std::cerr << e.what() << ": " << SDL_GetError() << '\n';
    return 1;
}
