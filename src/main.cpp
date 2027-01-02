#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

#include <eastwood/Exception.h>

#include <SDL3/SDL_main.h>

#include "Campaign.h"
#include "Application.h"
#include "Settings.h"
#include "ResMan.h"
#ifdef __EMSCRIPTEN__
#include <SDL3/SDL.h>
#include <boost/filesystem.hpp>
#include "PythonObjects.h"
#endif
#include "states/MainMenu.h"
#include "states/SkirmishGame.h"
#include "states/CutSceneState2.h"

int main(int argc, char* argv[])
{
    int result = EXIT_SUCCESS;
    try
    {
#ifdef __EMSCRIPTEN__
        setenv("PYTHONHOME", "/usr/local", 1);
        setenv("DOONLUNACY_CONFIG_DIR", "/doon-config", 1);
        // CI runs this on the same linked program, without any game assets.
        // Normal play below still enters the native Application and menus.
        if (argc == 2 && std::string(argv[1]) == "--wasm-probe") {
            InitPython();
            if (!boost::filesystem::is_regular_file(
                    "/usr/local/share/games/doonlunacy/python/settings.py"))
                throw std::runtime_error("Missing packaged game scripts");
            // These built-in modules require the SDK's separate static
            // mpdecimal, HACL and vendored Expat archives at link/runtime.
            boost::python::import("_decimal");
            boost::python::import("_sha2");
            boost::python::import("pyexpat");
            const auto json = boost::python::import("json");
            if (boost::python::extract<int>(json.attr("loads")("42"))() != 42)
                throw std::runtime_error("Target CPython/Boost.Python probe failed");
            if (!SDL_Init(SDL_INIT_VIDEO))
                throw std::runtime_error(SDL_GetError());
            SDL_Window* window = SDL_CreateWindow("Doon Lunacy native probe", 320, 240, 0);
            if (!window) throw std::runtime_error(SDL_GetError());
            SDL_Surface* surface = SDL_GetWindowSurface(window);
            if (!surface || !SDL_FillSurfaceRect(surface, nullptr, SDL_MapSurfaceRGB(surface, 15, 40, 70)) ||
                !SDL_UpdateWindowSurface(window))
                throw std::runtime_error(SDL_GetError());
            SDL_DestroyWindow(window);
            SDL_Quit();
            std::cout << "DOON_NATIVE_WASM_PROBE_OK" << std::endl;
            return EXIT_SUCCESS;
        }
#endif
        const bool forceDemo = argc == 2 && std::string(argv[1]) == "--demo";
        int scenario = 0;
        HOUSETYPE house = HOUSE_ATREIDES;
        if (argc == 3 && std::string(argv[1]) == "--campaign") {
            const std::string code(argv[2]);
            if (code.size() != 4 || code.find_first_not_of("0123456789", 1) != std::string::npos)
                throw std::invalid_argument("Expected a scenario code such as A001");
            switch (code.front()) {
                case 'A': house = HOUSE_ATREIDES; break;
                case 'O': house = HOUSE_ORDOS; break;
                case 'H': house = HOUSE_HARKONNEN; break;
                default: throw std::invalid_argument("Unknown campaign house");
            }
            scenario = std::stoi(code.substr(1));
            if (!campaignMission(scenario))
                throw std::invalid_argument("Campaign scenario out of range");
        } else if (argc > 1 && !forceDemo)
            throw std::invalid_argument("Usage: doonlunacy [--demo | --campaign A001]");

        auto* app = Application::Instance();
        app->Init();
        auto* root = app->RootState();
        const bool hasDemo = SkirmishGameState::hasDemoScenario();
        if (forceDemo && !hasDemo)
            throw std::runtime_error("The demo scenario SCENA999.INI is missing from DUNE.PAK");

        if (scenario) {
            if (!ResMan::Instance()->exists(campaignScenarioPath(house, scenario)))
                throw std::runtime_error("Selected mission missing from SCENARIO.PAK");
            root->PushState(new SkirmishGameState(house, scenario, SkirmishGameState::Mode::Campaign));
        } else if (hasDemo && (forceDemo || !ResMan::Instance()->exists("SCENARIO:SCENA001.INI")))
            root->PushState(new SkirmishGameState());
        else
            root->PushState(new MainMenuState());
        if (!scenario && !forceDemo && Settings::Instance()->GetPlayIntro())
            root->PushState(new CutSceneState("intro"));
        app->Run();
#ifdef __EMSCRIPTEN__
        // The browser callback owns teardown after successful registration.
        return EXIT_SUCCESS;
#endif
    }
    catch (const boost::python::error_already_set&)
    {
        PyErr_Print();
        result = EXIT_FAILURE;
    }
    catch (const eastwood::Exception& error)
    {
        std::cerr << "Doon Lunacy: " << error.getMessage() << '\n';
        result = EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Doon Lunacy: " << error.what() << '\n';
        result = EXIT_FAILURE;
    }
    Application::Destroy();
    Settings::Destroy();
    return result;
}
