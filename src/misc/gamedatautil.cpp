#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include <eastwood/Exception.h>

#include "Application.h"
#include "DataCache.h"
#include "GameData.h"
#include "Gfx.h"
#include "PythonObjects.h"
#include "ResMan.h"
#include "Settings.h"

int main(int argc, char* argv[])
{
    int result = EXIT_SUCCESS;
    try
    {
        InitPython();
        Settings::Instance()->load();
        auto* cache = DataCache::Instance();
        cache->Init();

        for (int i = 1; i < argc; ++i)
        {
            const std::string destination = std::string(argv[i]) + ".bmp";
            if (cache->getGameData(argv[i])->getImage()->saveBMP(destination) < 0)
                throw std::runtime_error("Could not write " + destination + ": " + SDL_GetError());
        }
    }
    catch (const boost::python::error_already_set&)
    {
        PyErr_Print();
        result = EXIT_FAILURE;
    }
    catch (const eastwood::Exception& error)
    {
        std::cerr << "gamedatautil: " << error.getMessage() << '\n';
        result = EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "gamedatautil: " << error.what() << '\n';
        result = EXIT_FAILURE;
    }

    Application::Destroy();
    DataCache::Destroy();
    ResMan::Destroy();
    Settings::Destroy();
    return result;
}
