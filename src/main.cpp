#include <cstdlib>
#include <iostream>

#include <eastwood/Exception.h>

#include "Application.h"
#include "Settings.h"
#include "states/MainMenu.h"
#include "states/CutSceneState2.h"

int main()
{
    int result = EXIT_SUCCESS;
    try
    {
        Application::Instance()->Init();
        Application::Instance()->RootState()->PushState(new MainMenuState());
        if (Settings::Instance()->GetPlayIntro())
            Application::Instance()->RootState()->PushState(new CutSceneState("intro"));
        Application::Instance()->Run();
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
