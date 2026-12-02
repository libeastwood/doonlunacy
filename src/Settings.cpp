#include <boost/python.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/filesystem/path.hpp>

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include "Application.h"
#include "Point.h"
#include "Settings.h"
#include "Strings.h"
#include "ResMan.h"
#include "SoundPlayer.h"

#ifndef GAME_DIR
#define GAME_DIR "."
#endif

namespace
{
bool hasGameScripts(const boost::filesystem::path& directory)
{
    boost::system::error_code error;
    return boost::filesystem::is_regular_file(directory / "python" / "settings.py", error);
}

boost::filesystem::path defaultGameDir()
{
#ifdef __linux__
    boost::system::error_code error;
    const auto executable = boost::filesystem::read_symlink("/proc/self/exe", error);
    if (!error)
    {
        const auto gameDir = executable.parent_path() / RELATIVE_GAME_DIR;
        if (hasGameScripts(gameDir))
            return gameDir.lexically_normal();
    }
#endif

    if (hasGameScripts(GAME_DIR))
        return GAME_DIR;
    return BUILD_GAME_DIR;
}
}

SETTINGSTYPE settings;

Settings::Settings()
{
    if (const char* configDir = std::getenv("DOONLUNACY_CONFIG_DIR"))
        m_configDir = configDir;

    if (m_configDir.empty())
    {
#ifdef _WIN32
        const char* home = std::getenv("USERPROFILE");
        const char* directoryName = "Doon Lunacy";
#else
        const char* home = std::getenv("HOME");
        const char* directoryName = ".doonlunacy";
#endif
        if (!home || !*home)
            throw std::runtime_error("Set DOONLUNACY_CONFIG_DIR to a configuration directory");
        m_configDir = (boost::filesystem::path(home) / directoryName).string();
    }

    ResMan::Instance()->addRes("CONFIG", new WritableDIRResource(m_configDir));
    m_maxPathSearch = 100;
    m_updated = false;
}

void Settings::load()
{
    python::dict config;
    config["data_dir"] = "DUNE2";
    config["debug"] = 8;
    config["game_speed"] = 4;
    config["city_plane_build_time"] = true;
    config["city_plane_purchase"] = true;
    config["city_plane_free_per_airport"] = true;
    config["game_dir"] = defaultGameDir().string();
    config["play_intro"] = false;

    python::dict graphics;
    graphics["width"] = 640;
    graphics["height"] = 480;
    graphics["fullscreen"] = false;

    python::dict sound;
    sound["sound_on"] = true;
    sound["sound_volume"] = 64;
    sound["response_volume"] = 100;
    sound["voice_volume"] = 128;
    sound["music_on"] = true;
    sound["music_volume"] = 64;
    sound["opl_emulator"] = static_cast<int>(CT_EMUOPL);

    main = python::import("__main__");
    python::object global = main.attr("__dict__");
    local = python::dict();

    const char* settingsFile = "CONFIG:config.py";
    const bool configExists = ResMan::Instance()->exists(settingsFile);
    if (configExists)
    {
        const auto path = ResMan::Instance()->getRealPath(settingsFile);
        python::exec_file(path.c_str(), global, local);
        const python::dict saved = python::extract<python::dict>(local["config"]);

        if (saved.has_key("graphics"))
            graphics.update(python::extract<python::dict>(saved["graphics"])());
        if (saved.has_key("sound"))
            sound.update(python::extract<python::dict>(saved["sound"])());
        config.update(saved);
    }
    config["graphics"] = graphics;
    config["sound"] = sound;
    local["config"] = config;

    m_dataDir = python::extract<std::string>(config["data_dir"]);
    m_debug = python::extract<int>(config["debug"]);
    m_gameSpeed = python::extract<int>(config["game_speed"]);
    m_gameDir = python::extract<std::string>(config["game_dir"]);
    m_playIntro = python::extract<bool>(config["play_intro"]);

    m_resolution.x = python::extract<uint16_t>(graphics["width"]);
    m_resolution.y = python::extract<uint16_t>(graphics["height"]);
    m_fullscreen = python::extract<bool>(graphics["fullscreen"]);

    m_soundOn = python::extract<bool>(sound["sound_on"]);
    m_sfxVolume = python::extract<int>(sound["sound_volume"]);
    m_responseVolume = python::extract<int>(sound["response_volume"]);
    m_voiceVolume = python::extract<int>(sound["voice_volume"]);
    m_musicOn = python::extract<bool>(sound["music_on"]);
    m_musicVolume = python::extract<int>(sound["music_volume"]);
    m_emuOpl = python::extract<int>(sound["opl_emulator"]);

    // Older configurations use the working directory to locate the scripts.
    if (m_gameDir == "." && !hasGameScripts(m_gameDir))
        m_gameDir = defaultGameDir().string();

    const auto pythonData = boost::filesystem::path(m_gameDir) / "python";
    python::import("sys").attr("path").attr("insert")(0, pythonData.string());

#ifndef LOG_DISABLED
    Log::Instance()->setDefaultVerbosity(LogVerbosity(m_debug));
#endif

    m_updated = !configExists;
    save();
}

void Settings::save()
{
    if (!m_updated)
        return;

    try
    {
        const python::object printConf = python::import("settings").attr("printconf");
        const python::object config = local["config"];
        const std::string configText = python::extract<std::string>(printConf("config", config));
        ResMan::Instance()->writeText("CONFIG:config.py", configText);
        m_updated = false;
    }
    catch (const python::error_already_set&)
    {
        PyErr_Print();
    }
    catch (const std::exception& error)
    {
        LOG(LV_ERROR, "Settings", "%s", error.what());
    }
}

void Settings::ParseFile(const char* fn)
{
    /*
       ifstream file(fn);

       if (!file.is_open()) 
       {
       printf("could not open config file '%s'\n", fn);
       return;
       }

       std::string line;

       while (!file.eof())
       {
       getline(file, line);


       };
       */
}

void Settings::ParseOptions(int argc, char* argv[])
{

}

EMUOPL Settings::GetEmuOpl() {
    // Don't permit other values, in such case, default to CT_EMUOPL
    switch(m_emuOpl){
        case CT_EMUOPL:
        case C_EMUOPL:
        case CK_EMUOPL:
        case CREAL_EMUOPL:
        case CANAL_EMUOPL:
            break;
        default:
            m_emuOpl = CT_EMUOPL;
            break;
    }
    return (EMUOPL)m_emuOpl;
}

EMUOPL Settings::ToggleEmuOpl(){
    switch(m_emuOpl){
        case CT_EMUOPL:
            m_emuOpl = C_EMUOPL;
            break;
        case C_EMUOPL:
            m_emuOpl = CK_EMUOPL;
            break;
        case CK_EMUOPL:
            m_emuOpl = CREAL_EMUOPL;
            break;
        case CREAL_EMUOPL:
            m_emuOpl = CANAL_EMUOPL;
            break;
        case CANAL_EMUOPL:
            m_emuOpl = CT_EMUOPL;
            break;
    }
    SoundPlayer::Instance()->changeEmuOpl((EMUOPL)m_emuOpl);
    local["config"]["sound"]["opl_emulator"] = m_emuOpl;
    m_updated = true;
    return (EMUOPL)m_emuOpl;

}

void Settings::SetGameSpeed(int speed)
{
    speed = std::clamp(speed, 1, 10);
    if (speed == m_gameSpeed)
        return;
    local["config"]["game_speed"] = m_gameSpeed = speed;
    m_updated = true;
}

UPoint Settings::ToggleResolution() {
    UPoint resolution;

    if(m_resolution.x < 800)
	resolution = UPoint(800, 600);
    else if(m_resolution.x < 1024)
	resolution = UPoint(1024, 768);
    else
	resolution = UPoint(640, 480);

    SetResolution(resolution);

    return m_resolution;
}

void Settings::SetResolution(UPoint resolution) {
    m_resolution = resolution;
    local["config"]["graphics"]["width"] = resolution.x;
    local["config"]["graphics"]["height"] = resolution.y;

    Application::Instance()->InitVideo();

    m_updated = true;


}

bool Settings::ToggleFullscreen() {
    local["config"]["graphics"]["fullscreen"] = m_fullscreen = !m_fullscreen;

    Application::Instance()->InitVideo();

    m_updated = true;

    return m_fullscreen;
}

