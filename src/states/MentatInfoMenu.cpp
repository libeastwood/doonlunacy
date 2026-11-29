#include "states/MentatInfoMenu.h"

#include "DataCache.h"
#include "GameData.h"
#include "Gfx.h"

#include "gui2/Button.h"
#include "gui2/Label.h"
#include "gui2/Frame.h"

#include <eastwood/StringFile.h>

#include <boost/bind.hpp>


MentatInfoMenuState::MentatInfoMenuState(HOUSETYPE newHouse, const std::string& message) : MentatMenuState(newHouse)
{
    m_butExit = new GraphicButton(DataCache::Instance()->getGameData("UI_MentatExit")->getImage()->getResized(), DataCache::Instance()->getGameData("UI_MentatExit_Pressed")->getImage()->getResized());
    m_butExit->setPosition(UPoint(200, 168).getScaled());
    m_butExit->onClick.connect(
        boost::bind(&MentatInfoMenuState::doExit, this) );    
    m_backgroundFrame->addChild(m_butExit);
    drawSpecificStuff();
    if (!message.empty()) {
        auto* text = new Label(message, 158, 0, 54);
        text->setPosition(SPoint(4, 4).getScaled());
        m_backgroundFrame->addChild(text);
    }
}

void MentatInfoMenuState::doExit()
{
    assert(mp_parent != NULL);
    PopState();
}
