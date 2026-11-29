#include <boost/python.hpp>
#include <assert.h>

#include "PlatformSDL.h"
#ifdef DOONLUNACY_USE_SDL3PP
#include "sdl3/IndexedVideo.h"
#include <SDL3pp/SDL3pp_events.h>
#include <SDL3pp/SDL3pp_init.h>
#include <SDL3pp/SDL3pp_mouse.h>
#include <algorithm>
#include <limits>
#else
#include <SDL_mixer.h>
#include "sdl/Palette.h"
#endif
#include <stdexcept>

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
    if (m_settingsLoaded)
        Settings::Instance()->save();

    SoundPlayer::Destroy();
    delete m_rootState;
    delete m_rootWidget;
    m_cursor.reset();
    m_screen.reset();

    FontManager::Destroy();
    DataCache::Destroy();
    ResMan::Destroy();
#ifdef DOONLUNACY_USE_SDL3PP
    m_window.reset();
    SDL::Quit();
#else
    Mix_CloseAudio();
    SDL_Quit();
#endif
}

void Application::Init()
{
    InitSettings();

#ifdef DOONLUNACY_USE_SDL3PP
    SDL::Init(SDL::INIT_VIDEO | SDL::INIT_AUDIO);
#else
    uint32_t flags = SDL_INIT_AUDIO | \
                   SDL_INIT_TIMER | \
                   SDL_INIT_VIDEO | \
                   SDL_INIT_NOPARACHUTE ;
    
    if (SDL_Init(flags) < 0)
        throw std::runtime_error(std::string("Could not initialize SDL: ") + SDL_GetError());

    SDL_EnableUNICODE(1);

    // replace NULL with a path to a 32x32 icon
    SDL_WM_SetCaption("Doon Lunacy", "paks/DUNE2.ICO");

    InitAudio();
#endif
    //InitNet();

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

#ifndef DOONLUNACY_USE_SDL3PP
void Application::InitAudio()
{

    printf("initialising sound.....\n");

    if ( Mix_OpenAudio(22050, MIX_DEFAULT_FORMAT, 2, 4096) < 0 )
    {
        throw std::runtime_error(std::string("Could not initialize audio: ") + Mix_GetError());
    }
    else
    {
        LOG(LV_INFO, "Application", "Allocated %d channels.\n", Mix_AllocateChannels(16)); 
    };
}

#endif

void Application::InitNet()
{
    /*
    // TODO move to net code 
    if (SDLNet_Init() < 0)
    {
        fprintf(stderr, "ERROR: Couldn't initialise networking: %s\n", SDLNet_GetError());
        Die();
    }

    for(int i=0;i<MAX_PLAYERS;i++)
        sockets[i] = NULL;
    */
}

void Application::SetPalette()
{
    eastwood::Palette palette = DataCache::Instance()->getPalette("DUNE:IBM.PAL");
    
    //This fixes white wheels. Is palette broken or sth??

    palette[205].r = 109;
    palette[205].g = 109;
    palette[205].b = 153;
    
    LOG(LV_INFO, "Application", "Setting palette %d colors", palette.size());
#ifdef DOONLUNACY_USE_SDL3PP
    if (!m_screen->setPalette(palette))
        throw std::runtime_error("Could not set the game palette");
#else
    SDL_Surface* display = SDL_GetVideoSurface();
    doonlunacy::sdl::Palette displayColors(palette);
    if (!m_screen->setPalette(palette) ||
        (display->format->palette &&
         !SDL_SetPalette(display, SDL_LOGPAL | SDL_PHYSPAL, displayColors, 0, palette.size())))
        throw std::runtime_error("Could not set the game palette");
#endif
    m_currentPalette = palette;

}

void Application::InitVideo()
{
    Settings* set = Settings::Instance();
    UPoint resolution = set->GetResolution();
    
#ifdef DOONLUNACY_USE_SDL3PP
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
#else
    int videoFlags = SDL_HWPALETTE | SDL_RESIZABLE;
    if (set->GetDoubleBuffered())
        videoFlags |= SDL_HWSURFACE | SDL_DOUBLEBUF;
    if (set->GetFullScreen())
        videoFlags |= SDL_FULLSCREEN;


    SDL_Surface *surface = SDL_SetVideoMode(resolution.x, resolution.y, 8, videoFlags);
    
    if (!surface)
        throw std::runtime_error(std::string("Could not set video mode: ") + SDL_GetError());

    *m_screen = surface;
    
    // reset the palette if we've got one 
    if (m_currentPalette)
        SetPalette();

    SDL_ShowCursor(SDL_DISABLE);
#endif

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

/*	Mix_Chunk* myChunk = DataCache::Instance()->getMusic(MUSIC_INTRO, 0);
	soundPlayer->playSound(myChunk);*/
}

void Application::Die()
{
#ifdef DOONLUNACY_USE_SDL3PP
    m_running = false;
#else
    FontManager::Destroy();
    Mix_CloseAudio();
    SDL_Quit();
    exit(EXIT_SUCCESS);
#endif
}

void Application::Run()
{
    uint32_t now = SDL_GetTicks();
    uint32_t then;
    // keep the frame rate down to around 25 fps
    const uint32_t min_frame_duration = 40; 

    uint32_t fps_start = now;
    int fps_frames = 0;
    const int fps_interval = 10 * 1000; // 10 seconds
    float fps;

//    Font* fnt = FontManager::Instance()->getFont("INTRO:INTRO.FNT");
    
    m_running = true;

    assert(m_rootWidget != NULL);

    gpaloff = 0 ;


    while (m_running)
    {
        HandleEvents();
        if (!m_running)
            break;

        m_screen->fillRect(m_clearColor);
        SoundPlayer::Instance()->releaseFinishedSounds();
        
        then = now;
        now = SDL_GetTicks();

        #if 1
        // dont steal all the processing time 
        // FIXME: If user clicks when SDL_Delay is run, input will be ignored.
        if (now - then < min_frame_duration)
        {
            SDL_Delay(min_frame_duration - (now - then));
            now = SDL_GetTicks();
        };
        #endif
        float dt = float(now - then) / 1000.0f;

        if (m_rootState->Execute(dt) == -1) m_running = false;

        m_rootWidget->draw(*m_screen, SPoint(0, 0));

        BlitCursor();
#if 0 
        fnt->render((const char*)"ABCDEFGHIJKLMOPQRSTUVWXYZ", m_screen->getSurface(), 10, 10, gpaloff);
        fnt->render((const char*)"abcdefghijklmnopqrstuvwxz", m_screen->getSurface(), 10, 30, gpaloff);

        SDL_Rect pdest = {10, 10, 5, 10};

        for (uint32_t i=0; i!=256; i++)
        {
            pdest.x = 7 * i;
            SDL_FillRect(m_screen->getSurface(), &pdest, i);
        }    
#endif
#ifdef DOONLUNACY_USE_SDL3PP
        doonlunacy::sdl3::presentFrame(*m_window, m_screen->getSurface());
#else
        SDL_Surface* display = SDL_GetVideoSurface();
        SDL_BlitSurface(m_screen->getSurface(), nullptr, display, nullptr);
        SDL_Flip(display);
#endif

        fps_frames ++;

        if (now > fps_start + fps_interval)
        {
            fps = fps_frames / (float(now - fps_start) / 1000.0);

            printf("fps: %f\n", fps);

            fps_frames = 0;
            fps_start = now;
        };
    };
    
    LOG(LV_INFO, "Application", "done");
}

#ifdef DOONLUNACY_USE_SDL3PP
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
#endif

void Application::HandleEvents()
{
#ifdef DOONLUNACY_USE_SDL3PP
    while (m_running) {
        const auto event = SDL::PollEvent();
        if (!event)
            break;
        switch (event->type) {
        case SDL::EVENT_QUIT:
        case SDL::EVENT_WINDOW_CLOSE_REQUESTED:
            m_running = false;
            break;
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
                                        windowPoint(event->button.x, event->button.y));
            break;
        case SDL::EVENT_KEY_DOWN:
        case SDL::EVENT_KEY_UP: {
            KeyInput key{event->key.key, event->key.mod};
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
#else
    SDL_Event event;

    while (m_running && SDL_PollEvent(&event))
    {
        switch (event.type)
        {
            case SDL_QUIT:
                fprintf(stderr,"QUIT!\n");
                m_running = false;
                break;
	    case SDL_VIDEORESIZE:
		Settings::Instance()->SetResolution(UPoint(event.resize.w, event.resize.h));
		break;
            case SDL_MOUSEMOTION:
                m_cursorX = event.motion.x;
                m_cursorY = event.motion.y;

                m_rootWidget->handleMotion(SPoint(event.motion.x, event.motion.y)); 
                break;
            case SDL_MOUSEBUTTONDOWN:
                gpaloff++;
                m_rootWidget->handleButtonDown( event.button.button,
                                                SPoint(event.button.x, event.button.y));
                break;
            case SDL_MOUSEBUTTONUP:
                m_rootWidget->handleButtonUp(   event.button.button,
                                                SPoint(event.button.x, event.button.y));
                break;
            case SDL_KEYDOWN:
                if (event.key.keysym.sym == SDLK_F11)
                    Settings::Instance()->ToggleFullscreen();
            
                m_rootWidget->handleKeyDown(&(event.key.keysym));
                break;
            case SDL_KEYUP:
                m_rootWidget->handleKeyUp(&(event.key.keysym));
                break;
        }
    }
#endif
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

