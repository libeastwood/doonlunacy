#include "IndexedVideo.h"

#include <SDL3pp/SDL3pp_events.h>
#include <SDL3pp/SDL3pp_init.h>
#include <SDL3pp/SDL3pp_main.h>
#include <eastwood/CpsFile.h>
#include <eastwood/Exception.h>
#include <eastwood/PalFile.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <utility>

int main(int argc, char** argv)
{
    if (argc < 2 || argc > 3) {
        std::cerr << "Usage: doonlunacy-sdl3-preview FILE.CPS [FILE.PAL]\n";
        return 2;
    }

    try {
        eastwood::Palette palette(0);
        if (argc == 3) {
            std::ifstream stream(argv[2], std::ios::binary | std::ios::ate);
            if (stream.tellg() != 768)
                throw std::runtime_error("Expected a 768-byte Westwood PAL file");
            stream.seekg(0);
            palette = eastwood::PalFile(stream).getPalette();
            if (!stream)
                throw std::runtime_error("Could not read the palette");
        }

        std::ifstream stream(argv[1], std::ios::binary);
        if (!stream)
            throw std::runtime_error("Could not open the CPS file");
        const auto frame = eastwood::CpsFile(stream, std::move(palette)).getSurface();
        if (!stream)
            throw std::runtime_error("Could not read the CPS image");

        std::atexit(SDL::Quit);
        SDL::Init(SDL::INIT_VIDEO);
        SDL::Window window("Doon Lunacy", {frame.width() * 2, frame.height() * 2},
                           SDL::WINDOW_RESIZABLE);
        doonlunacy::sdl3::presentIndexedFrame(window, frame);

        while (true) {
            const auto event = SDL::WaitEvent();
            switch (event.type) {
            case SDL::EVENT_QUIT:
            case SDL::EVENT_WINDOW_CLOSE_REQUESTED:
                return 0;
            case SDL::EVENT_KEY_DOWN:
                if (event.key.key == SDLK_ESCAPE)
                    return 0;
                break;
            case SDL::EVENT_WINDOW_EXPOSED:
            case SDL::EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                doonlunacy::sdl3::presentIndexedFrame(window, frame);
                break;
            }
        }
    } catch (const eastwood::Exception& error) {
        std::cerr << error.getMessage().c_str() << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}
