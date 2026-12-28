#include "LiveGraphics.h"
#include <boost/bind.hpp>
#include <algorithm>

#include "states/OptionsMenu.h"

#include "Application.h"
#include "GameMan.h"
#include "Settings.h"
#include "SoundPlayer.h"

#include "gui2/Button.h"
#include "gui2/Frame.h"
#include "gui2/Label.h"
#include "gui2/HScale.h"
#include "gui2/VBox.h"

namespace {
class OptionsOkButton : public BoringButton
{
public:
    using BoringButton::BoringButton;

    bool handleKeyDown(KeyInput* key) override
    {
        constexpr auto modifiers = SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI | SDL_KMOD_SHIFT;
        if (key->sym != SDLK_ESCAPE || (key->mod & modifiers) || !visible() || !enabled())
            return false;
        onClick();
        return true;
    }
};
}

OptionsMenuState::OptionsMenuState(bool cityRules) : MainMenuBaseState()
{
    std::string m_caption;
    UPoint resolution = set->GetResolution();

    set->GetFullScreen() ? m_caption = "Fullscreen" : m_caption = "Window mode";
        
    m_butWindowMode = new BoringButton(m_caption);
    m_butWindowMode->setSize(UPoint(bw, bh));
    m_butWindowMode->onClick.connect(
            boost::bind(&OptionsMenuState::doScreenMode, this) );
   
    m_vbox->addChild(m_butWindowMode);

    m_caption = resolution;
    m_caption.erase(0,1);
    m_caption.erase(m_caption.size()-1, m_caption.size());

    /*
    switch (set->GetWidth())
    {
        case 640:
            m_caption = "640x480";
            break;
                
        case 800:
            m_caption = "800x600";
            break;
                
        case 1024:
            m_caption = "1024x768";
            break;
    
    }*/
    
    m_butResolution = new BoringButton(m_caption);
    m_butResolution->setSize(UPoint(bw,bh));
    m_butResolution->onClick.connect(
            boost::bind(&OptionsMenuState::doResolution, this) );
   
    m_vbox->addChild(m_butResolution);

    set->GetSound() ? m_caption = "Sound On" : m_caption = "Sound Off";
    m_butSound = new BoringButton(m_caption);
    m_butSound->setSize(UPoint(bw, bh));
    m_butSound->onClick.connect(
            boost::bind(&OptionsMenuState::doSound, this) );
            
    m_vbox->addChild(m_butSound);            
    
    set->GetMusic() ? m_caption = "Music On" : m_caption = "Music Off";
    m_butMusic = new BoringButton(m_caption);
    m_butMusic->setSize(UPoint(bw, bh));
    m_butMusic->onClick.connect(
            boost::bind(&OptionsMenuState::doMusic, this) );
            
    m_vbox->addChild(m_butMusic); 

    set->GetPlayIntro() ? m_caption = "Intro On" : m_caption = "Intro Off";
    m_butIntro = new BoringButton(m_caption);
    m_butIntro->setSize(UPoint(bw, bh));
    m_butIntro->onClick.connect(
            boost::bind(&OptionsMenuState::doIntro, this) );
            
    m_vbox->addChild(m_butIntro); 

    /* Disabled for now as we don't currently don't ship several opl emulators..
    m_caption = "OPL Emulator ";
    char num[2];
    snprintf(num, 2, "%d", set->GetEmuOpl());
    m_caption += num;
    m_butEmuOpl = new BoringButton(m_caption);
    m_butEmuOpl->setSize(UPoint(bw, bh));
    m_butEmuOpl->onClick.connect(
            boost::bind(&OptionsMenuState::doEmuOpl, this) );
   
    m_vbox->addChild(m_butEmuOpl);
*/
    auto* speedLabel = new Label("Game speed");
    speedLabel->setSize(SPoint(bw, bh));
    m_vbox->addChild(speedLabel);
    m_hscaleGameSpeed = new HScale(1, 10, std::clamp(set->GetGameSpeed(), 1, 10));
    m_vbox->addChild(m_hscaleGameSpeed);

    if (cityRules) {
        const auto caption = [](bool timed) { return timed ? "City planes: timed" : "City planes: instant"; };
        auto* planes = new BoringButton(caption(GameMan::Instance()->cityPlaneBuildTime()));
        planes->setSize(UPoint(bw, bh));
        planes->onClick.connect([this, planes, caption] {
            auto& game = *GameMan::Instance();
            const bool timed = !game.cityPlaneBuildTime();
            game.setCityPlaneBuildTime(timed);
            set->setCityPlaneBuildTime(timed);
            planes->setCaption(caption(timed));
        });
        m_vbox->addChild(planes);

        const auto purchaseCaption = [](bool enabled) { return enabled ? "Plane purchases: on" : "Plane purchases: off"; };
        auto* purchases = new BoringButton(purchaseCaption(GameMan::Instance()->cityPlanePurchase()));
        purchases->setSize(UPoint(bw, bh));
        purchases->onClick.connect([this, purchases, purchaseCaption] {
            auto& game = *GameMan::Instance();
            const bool enabled = !game.cityPlanePurchase();
            game.setCityPlanePurchase(enabled);
            set->setCityPlanePurchase(enabled);
            purchases->setCaption(purchaseCaption(enabled));
        });
        m_vbox->addChild(purchases);

        const auto freeCaption = [](bool perAirport) { return perAirport ? "Free plane: per airport" : "Free plane: per house"; };
        auto* freePlanes = new BoringButton(freeCaption(GameMan::Instance()->cityPlaneFreePerAirport()));
        freePlanes->setSize(UPoint(bw, bh));
        freePlanes->onClick.connect([this, freePlanes, freeCaption] {
            auto& game = *GameMan::Instance();
            const bool perAirport = !game.cityPlaneFreePerAirport();
            game.setCityPlaneFreePerAirport(perAirport);
            set->setCityPlaneFreePerAirport(perAirport);
            freePlanes->setCaption(freeCaption(perAirport));
        });
        m_vbox->addChild(freePlanes);
    }

    m_butOk = new OptionsOkButton("Ok (Esc)");
    m_butOk->setSize(UPoint(bw, bh));
    m_butOk->onClick.connect(
            boost::bind(&OptionsMenuState::doOk, this) );
   
    m_vbox->addChild(m_butOk);
    auto* graphics = new BoringButton("Toggle 3D view");
    graphics->setSize(UPoint(bw, bh));
    graphics->onClick.connect([] { LiveGraphics::toggle(); });
    m_vbox->addChild(graphics);
}

void OptionsMenuState::resize()
{
    MainMenuBaseState::resize();
    const int bottom = set->GetResolution().y - m_menuFrame->h;
    m_menuFrame->y = std::clamp(m_menuFrame->y, 0, std::max(0, bottom));
}

//FIXME: doSound, doMusic,doScreenMode and future functions with bool value could be
//handled using one function e.g. toggleSetting(variable_name);
void OptionsMenuState::doSound()
{
    set->ToggleSound();
    std::string caption;
    set->GetSound() ? caption = "Sound On" : caption = "Sound Off";
    m_butSound->setCaption(caption);    
}

void OptionsMenuState::doMusic()
{
    set->ToggleMusic();
    if (!set->GetMusic())
        SoundPlayer::Instance()->stopMusic();

    std::string caption;
    set->GetMusic() ? caption = "Music On" : caption = "Music Off";
    m_butMusic->setCaption(caption);    
}

void OptionsMenuState::doIntro()
{
    set->ToggleIntro();
    std::string caption;
    set->GetPlayIntro() ? caption = "Intro On" : caption = "Intro Off";
    m_butIntro->setCaption(caption);    
}

void OptionsMenuState::doEmuOpl()
{
	std::string caption = "OPL Emulator ";
	char num[2];
	snprintf(num, 2, "%d", Settings::Instance()->ToggleEmuOpl());
	caption += num;
	m_butEmuOpl->setCaption(caption);
}

void OptionsMenuState::doOptions()
{
    printf("Options");
}

void OptionsMenuState::doOk()
{
    assert(mp_parent != NULL);
    set->SetGameSpeed(m_hscaleGameSpeed->value());
    set->save();
    PopState();
}

void OptionsMenuState::doResolution()
{
    UPoint resolution = set->ToggleResolution();
    std::string res = resolution;
    res.erase(0,1);
    res.erase(res.size()-1, res.size());
    m_butResolution->setCaption(res);
}

void OptionsMenuState::doScreenMode()
{
    bool newSetting = set->ToggleFullscreen();

    newSetting ? m_butWindowMode->setCaption("Fullscreen") :
    m_butWindowMode->setCaption("Window mode");
}
