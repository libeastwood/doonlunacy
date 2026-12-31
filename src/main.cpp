#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

#include <eastwood/Exception.h>

#include <SDL3/SDL_main.h>

#include "Application.h"
#include "Settings.h"
#include "ResMan.h"
#include "states/MainMenu.h"
#include "states/SkirmishGame.h"
#include "states/CutSceneState2.h"

int main(int argc, char* argv[])
{
    int result = EXIT_SUCCESS;
    try
    {
        const bool forceDemo = argc == 2 && std::string(argv[1]) == "--demo";
        if (argc > 1 && !forceDemo)
            throw std::invalid_argument("Usage: doonlunacy [--demo]");

        auto* app = Application::Instance();
        app->Init();
        auto* root = app->RootState();
        const bool hasDemo = SkirmishGameState::hasDemoScenario();
        if (forceDemo && !hasDemo)
            throw std::runtime_error("The demo scenario SCENA999.INI is missing from DUNE.PAK");

        if (hasDemo && (forceDemo || !ResMan::Instance()->exists("SCENARIO:SCENA001.INI")))
            root->PushState(new SkirmishGameState());
        else
            root->PushState(new MainMenuState());
        if (!forceDemo && Settings::Instance()->GetPlayIntro())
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
