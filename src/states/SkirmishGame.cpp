#include "states/SkirmishGame.h"

#include <algorithm>
#include <cstdio>

#include "Settings.h"
#include "gui2/Frame.h"

SkirmishGameState::SkirmishGameState(HOUSETYPE house, int level)
    : GameMenuState(house), m_level(level)
{
}

int SkirmishGameState::Execute(float dt)
{
    if (m_drawMenu)
    {
        static const char houseCodes[] = {'A', 'O', 'H', 'S', 'F', 'M'};
        char mission[32];
        std::snprintf(mission, sizeof(mission), "SCENARIO:SCEN%c%03d.INI",
                      houseCodes[m_house], m_level);

        if (!GameMan::Instance()->LoadScenario(mission, m_house))
            return -1;
    }

    return GameMenuState::Execute(dt);
}

void SkirmishGameState::draw()
{
    m_mapWidget = new MapWidget();
    m_mapWidget->setMapPosition(GameMan::Instance()->getTacticalPos());
    m_backgroundFrame->addChild(m_mapWidget);
    GameMenuState::draw();
}

void SkirmishGameState::resize()
{
    GameMenuState::resize();

    const UPoint resolution = set->GetResolution();
    const UPoint position(0, m_topFrame->getSize().y);
    const MapClass* map = GameMan::Instance()->GetMap();
    const int width = std::max(0, static_cast<int>(resolution.x) - m_sideBarFrame->getSize().x);
    const int height = std::max(0, static_cast<int>(resolution.y) - position.y);

    m_mapWidget->setPosition(position);
    m_mapWidget->setSize(UPoint(std::min(width, map->w * BLOCKSIZE),
                                std::min(height, map->h * BLOCKSIZE)));
}
