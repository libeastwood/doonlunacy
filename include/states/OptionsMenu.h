#ifndef DUNE_OPTIONSMENU_H
#define DUNE_OPTIONSMENU_H

#include "MainMenuBase.h"

class BoringButton;
class HScale;

class OptionsMenuState  : public MainMenuBaseState 
{
    public:
      explicit OptionsMenuState(bool cityRules = false);

      void doMusic();
      void doOptions();
      void doOk();
      void doResolution();
      void doScreenMode();
      void doSound();
      void doIntro();
      void doEmuOpl();	
      virtual const char* GetName() { return "OptionsMenuState"; }

    protected:
      void resize() override;

    private:
      BoringButton* m_butResolution;
      BoringButton* m_butWindowMode;
      BoringButton* m_butOk;
      BoringButton* m_butSound;
      BoringButton* m_butMusic;
      BoringButton* m_butIntro;
      BoringButton* m_butEmuOpl;
      HScale* m_hscaleGameSpeed;
};

#endif // DUNE_OPTIONSMENU_H
