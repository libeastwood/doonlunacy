#include "LiveGraphics.h"
#include "BattleObserver.h"
#include <boost/python.hpp>
#include <assert.h>

#include "PlatformSDL.h"
#include "sdl3/IndexedVideo.h"
#include <SDL3pp/SDL3pp_events.h>
#include <SDL3pp/SDL3pp_init.h>
#include <SDL3pp/SDL3pp_mouse.h>
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <iostream>
#include <eastwood/Exception.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "Application.h"
#include "Colours.h"
#include "DataCache.h"
#include "FontManager.h"
#include "GameData.h"
#include "DuneConstants.h"
#include "Gfx.h"
#include "Log.h"
#include "PythonObjects.h"
#include "ResMan.h"
#include "Settings.h"
#include "SoundPlayer.h"
#include "states/TopLevelState.h"
#include "gui2/Container.h"

#include "houses.h"

uint8_t gpaloff;

Application::Application() :
    m_screen(new Image()),
    m_currentPalette(0), m_rootState(NULL), m_rootWidget(NULL), m_running(false), m_settingsLoaded(false),
    m_cursorX(0), m_cursorY(0), m_cursorFrame(CURSOR_NORMAL), m_clearColor(0)
{
}

Application::~Application()
{
    LiveGraphics::shutdown();
    if (m_settingsLoaded)
        Settings::Instance()->save();

    delete m_rootState;
    SoundPlayer::Destroy();
    delete m_rootWidget;
    m_cursor.reset();
    m_screen.reset();

    FontManager::Destroy();
    DataCache::Destroy();
    ResMan::Destroy();
    m_window.reset();
    SDL::Quit();
}

void Application::Init()
{
    InitSettings();

    SDL::Init(SDL::INIT_VIDEO | SDL::INIT_AUDIO);

    // force font manager to be loaded 
    FontManager::Instance();

    //mutex_button = SDL_CreateMutex();
    //mutex_currentWidget = SDL_CreateMutex();
    //mutex_playersJoined = SDL_CreateMutex();


    m_rootWidget = new Container();


    houseColour[HOUSE_ATREIDES]     = COLOUR_ATREIDES;
    houseColour[HOUSE_ORDOS]        = COLOUR_ORDOS;
    houseColour[HOUSE_HARKONNEN]    = COLOUR_HARKONNEN;
    houseColour[HOUSE_SARDAUKAR]    = COLOUR_SARDAUKAR;
    houseColour[HOUSE_FREMEN]       = COLOUR_FREMEN;
    houseColour[HOUSE_MERCENARY]    = COLOUR_MERCENARY;

    //printf("loading mentat.....\n");
    //MentatClass* m = new MentatClass();
    //setMentat( m );
    //MentatClass::Instance();
    ::InitPython();

    Settings::Instance()->load();
    m_settingsLoaded = true;

    InitVideo();

    LoadData();

    //char versionString[100];
    //sprintf(versionString, "%s", VERSION);
    //menuText = TTF_RenderText_Solid(font[16], versionString, palette->colors[COLOUR_BLACK]);

    //init_loadWindow();

    //realign_buttons();

    m_rootState = new TopLevelState();
    //m_rootState->PushState( new MainMenuState() );
    //m_rootState->PushState( new IntroState() );
    //m_rootState->PushState( new MainMenuState() );
}

void Application::InitSettings()
{
    settings.concreteRequired = true;
    settings.gameType = ORIGINAL;
    settings.playerType = SINGLE;

    settings.gamespeed = 10;

    settings.playerNum = HOUSE_ATREIDES;

    settings.playerHouse[settings.playerNum] = settings.playerNum;

    strcpy(settings.localPlayerName, "Player");
}


void Application::SetPalette()
{
    eastwood::Palette palette = DataCache::Instance()->getPalette("DUNE:IBM.PAL");
    
    //This fixes white wheels. Is palette broken or sth??

    palette[205].r = 109;
    palette[205].g = 109;
    palette[205].b = 153;
    
    LOG(LV_INFO, "Application", "Setting palette %d colors", palette.size());
    if (!m_screen->setPalette(palette))
        throw std::runtime_error("Could not set the game palette");
    m_currentPalette = palette;

}

void Application::InitVideo()
{
    Settings* set = Settings::Instance();
    UPoint resolution = set->GetResolution();
    
    if (!m_window) {
        m_window.emplace("Doon Lunacy", SDL::Point{resolution.x, resolution.y}, SDL::WINDOW_RESIZABLE);
        SDL::HideCursor();
    }
    const bool fullscreen = set->GetFullScreen();
    if (fullscreen != bool(m_window->GetFlags() & SDL::WINDOW_FULLSCREEN))
        m_window->SetFullscreen(fullscreen);
    const auto windowSize = m_window->GetSize();
    if (!fullscreen && (windowSize.x != resolution.x || windowSize.y != resolution.y))
        m_window->SetSize({resolution.x, resolution.y});

    m_screen = std::make_shared<Image>(
        eastwood::Surface(resolution.x, resolution.y, 8, m_currentPalette));
    if (m_currentPalette)
        SetPalette();

    m_rootWidget->setSize(resolution);
    m_rootWidget->setPosition(UPoint(0, 0));
}

void Application::LoadData()
{
    LOG(LV_INFO, "Application", "Loading resources");
    DataCache::Instance()->Init();
    
    SetPalette();
    m_cursor = DataCache::Instance()->getGameData("UI_MouseCursor")->getImage();

    LOG(LV_INFO, "Application", "Starting sound...");
    SoundPlayer::Instance();
}

void Application::Run()
{
    m_running = true;
    assert(m_rootWidget != NULL);
    gpaloff = 0;
    m_fpsStart = SDL_GetTicks();
    m_fpsFrames = 0;
    m_frameClock.start(m_fpsStart);
#ifdef __EMSCRIPTEN__
    // The browser owns scheduling. Returning from main must not destroy the
    // singleton; browserFrame shuts it down when the game actually exits.
    emscripten_set_main_loop_arg(&Application::browserFrame, this, 25, false);
#else
    while (m_running)
        runFrame(false);
    LOG(LV_INFO, "Application", "done");
#endif
}

void Application::runFrame(bool browser)
{
    if (BattleObserver::beginFrame()) m_rootWidget->cancelInput();
    HandleEvents();
    if (!m_running)
        return;

    m_screen->fillRect(m_clearColor);
    SoundPlayer::Instance()->releaseFinishedSounds();

    auto now = SDL_GetTicks();
    if (!browser) {
        const auto delay = m_frameClock.delay(now);
        if (delay) SDL_Delay(delay);
        now = SDL_GetTicks();
    }
    const auto dt = m_frameClock.advance(now, browser);
    if (m_rootState->Execute(dt) == -1) m_running = false;
    BattleObserver::finishFrame();

    m_rootWidget->draw(*m_screen, SPoint(0, 0));
    if (!m_mouseRouter) BlitCursor();
    doonlunacy::sdl3::presentFrame(*m_window, m_screen->getSurface());

    ++m_fpsFrames;
    if (now - m_fpsStart >= 10000) {
        printf("fps: %f\n", m_fpsFrames / (float(now - m_fpsStart) / 1000.0f));
        m_fpsFrames = 0;
        m_fpsStart = now;
    }
}

#ifdef __EMSCRIPTEN__
void Application::browserFrame(void* context) noexcept
{
    auto* app = static_cast<Application*>(context);
    try {
        app->runFrame(true);
    } catch (const boost::python::error_already_set&) {
        PyErr_Print();
        app->m_running = false;
    } catch (const eastwood::Exception& error) {
        std::cerr << "Doon Lunacy browser frame failed: " << error.getMessage() << std::endl;
        app->m_running = false;
    } catch (const std::exception& error) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Doon Lunacy browser frame failed: %s", error.what());
        app->m_running = false;
    } catch (...) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Doon Lunacy browser frame failed");
        app->m_running = false;
    }
    if (!app->m_running) {
        emscripten_cancel_main_loop();
        // Keep the same destruction order as the desktop entry point.
        Application::Destroy();
        Settings::Destroy();
    }
}
#endif

SDL_Point gameResolution()
{
    const auto size = Settings::Instance()->GetResolution();
    return {size.x, size.y};
}

SPoint Application::windowPoint(float x, float y) const
{
    const auto frame = gameResolution();
    const auto viewport = doonlunacy::sdl3::frameViewport(frame, m_window->GetSize());
    const auto scaledX = (x - viewport.x) * frame.x / viewport.w;
    const auto scaledY = (y - viewport.y) * frame.y / viewport.h;
    return SPoint(std::clamp(static_cast<int>(scaledX), 0, frame.x - 1),
                  std::clamp(static_cast<int>(scaledY), 0, frame.y - 1));
}

void Application::setSplitMouseRouter(MouseRouter router)
{
    m_mouseRouter = std::move(router);
    if (m_window) SDL_SetWindowRelativeMouseMode(m_window->get(), bool(m_mouseRouter));
}

void Application::HandleEvents()
{
    while (const auto event = SDL::PollEvent()) {
        if (BattleObserver::ownsInput()) {
            switch (event->type) {
            case SDL::EVENT_MOUSE_MOTION:
            case SDL::EVENT_MOUSE_BUTTON_DOWN:
            case SDL::EVENT_MOUSE_BUTTON_UP:
            case SDL::EVENT_MOUSE_WHEEL:
            case SDL::EVENT_KEY_DOWN:
            case SDL::EVENT_KEY_UP:
                continue;
            default: break;
            }
        }
        if (m_mouseRouter) {
            const auto frame = gameResolution();
            const auto viewport = doonlunacy::sdl3::frameViewport(frame, m_window->GetSize());
            if (m_mouseRouter(*event, float(frame.x)/std::max(1,viewport.w), float(frame.y)/std::max(1,viewport.h)))
                continue;
        }
        switch (event->type) {
        case SDL::EVENT_QUIT:
        case SDL::EVENT_WINDOW_CLOSE_REQUESTED:
            m_running = false;
            return;
        case SDL::EVENT_WINDOW_RESIZED: {
            auto* settings = Settings::Instance();
            const int width = event->window.data1;
            const int height = event->window.data2;
            const auto resolution = settings->GetResolution();
            if (!settings->GetFullScreen() && width > 0 && height > 0 &&
                width <= std::numeric_limits<int16_t>::max() &&
                height <= std::numeric_limits<int16_t>::max() &&
                (width != resolution.x || height != resolution.y))
                settings->SetResolution(UPoint(width, height));
            break;
        }
        case SDL::EVENT_WINDOW_FOCUS_LOST:
        case SDL::EVENT_WINDOW_MOUSE_LEAVE:
            m_rootWidget->cancelInput();
            break;
        case SDL::EVENT_MOUSE_MOTION: {
            const auto point = windowPoint(event->motion.x, event->motion.y);
            m_cursorX = point.x;
            m_cursorY = point.y;
            m_rootWidget->handleMotion(point);
            break;
        }
        case SDL::EVENT_MOUSE_BUTTON_DOWN:
            ++gpaloff;
            m_rootWidget->handleButtonDown(event->button.button,
                                          windowPoint(event->button.x, event->button.y));
            break;
        case SDL::EVENT_MOUSE_BUTTON_UP:
            m_rootWidget->handleButtonUp(event->button.button,
                                        windowPoint(event->button.x, event->button.y), event->button.clicks);
            break;
        case SDL::EVENT_MOUSE_WHEEL: {
            const int64_t steps = event->wheel.integer_y;
            if (steps != 0) {
                const auto point = windowPoint(event->wheel.mouse_x, event->wheel.mouse_y);
                m_rootWidget->handleWheel(event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -steps : steps, point);
            }
            break;
        }
        case SDL::EVENT_KEY_DOWN:
        case SDL::EVENT_KEY_UP: {
            KeyInput key{event->key.key, event->key.mod};
            if (key.sym != SDLK_UNKNOWN && key.sym == LiveGraphics::shortcut() &&
                !(key.mod & (SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
                if (event->type == SDL::EVENT_KEY_DOWN && !event->key.repeat)
                    LiveGraphics::toggle();
                break;
            }
            if (event->type == SDL::EVENT_KEY_UP)
                m_rootWidget->handleKeyUp(&key);
            else if (!event->key.repeat) {
                if (key.sym == SDLK_F11)
                    Settings::Instance()->ToggleFullscreen();
                m_rootWidget->handleKeyDown(&key);
            }
            break;
        }
        default:
            break;
        }
    }
}

void Application::BlitCursor()
{
    Rect src(0,0,16,16);
    UPoint dest(m_cursorX, m_cursorY);
    //src.w = surface->w / NUM_CURSORS;
    //src.h = surface->h;
    //src.x = src.w * m_cursorFrame;
    //src.y = 0;

    //reposition image so pointing on right spot

    switch (m_cursorFrame)
    {
    case CURSOR_NORMAL: src.setPosition(UPoint(0,0)); break;
    case CURSOR_UP: src.setPosition(UPoint(16,0)); break;
    case CURSOR_RIGHT: src.setPosition(UPoint(32,0)); break;
    case CURSOR_DOWN: src.setPosition(UPoint(48,0)); break;
    case CURSOR_LEFT: src.setPosition(UPoint(64,0)); break;
    case CURSOR_TARGET: src.setPosition(UPoint(80,0)); break;
    case CURSOR_SELECTION: src.setPosition(UPoint(96,0)); break;
    case NUM_CURSORS: break;
    }
    
    m_screen->blitFrom(*m_cursor, src, dest);
}

