#include <cstdlib>
#include <iostream>

#include "Application.h"
#include "Settings.h"
#include "states/MainMenu.h"
#include "states/CutSceneState2.h"

namespace boost {

	void throw_exception(std::exception const & e)
	{

	}

}

int main()
{
    try
    {
        Application::Instance()->Init();
        Application::Instance()->RootState()->PushState(new MainMenuState());
        if (Settings::Instance()->GetPlayIntro())
            Application::Instance()->RootState()->PushState(new CutSceneState("intro"));
        Application::Instance()->Run();
        Application::Destroy();
        Settings::Destroy();
    }
    catch (const boost::python::error_already_set&)
    {
        PyErr_Print();
        return EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Doon Lunacy: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
