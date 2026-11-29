#include "states/SkirmishGame.h"

#include <algorithm>
#include <cstdio>

#include "Settings.h"
#include "ResMan.h"
#include "gui2/Button.h"
#include "gui2/Frame.h"
#include "gui2/Label.h"

namespace {
constexpr const char* demoScenario = "DUNE:SCENA999.INI";
}

SkirmishGameState::SkirmishGameState(HOUSETYPE house, int level)
    : GameMenuState(house)
{
    static const char houseCodes[] = {'A', 'O', 'H', 'S', 'F', 'M'};
    char mission[32];
    std::snprintf(mission, sizeof(mission), "SCENARIO:SCEN%c%03d.INI",
                  houseCodes[m_house], level);
    m_scenario = mission;
}

SkirmishGameState::SkirmishGameState()
    : GameMenuState(HOUSE_ATREIDES, true), m_scenario(demoScenario)
{
}

bool SkirmishGameState::hasDemoScenario()
{
    return ResMan::Instance()->exists(demoScenario);
}

bool SkirmishGameState::loadScenario()
{
    auto* game = GameMan::Instance();
    if (!game->LoadScenario(m_scenario, m_house, true))
        return false;

    // Maps with only one side can still serve as practice or editor maps.
    m_trackOutcome = game->getSkirmishOutcome() == SkirmishOutcome::Ongoing;
    m_outcome = SkirmishOutcome::Ongoing;
    return true;
}

int SkirmishGameState::Execute(float dt)
{
    if (m_drawMenu && !loadScenario())
        return -1;

    if (m_restartRequested)
    {
        m_restartRequested = false;
        if (!loadScenario())
            return -1;
        m_mapWidget->resetScenario(GameMan::Instance()->getTacticalPos());
        showOutcome();
    }

    if (m_outcome != SkirmishOutcome::Ongoing)
    {
        GameMan::Instance()->Update(dt, false);
        return MenuBaseState::Execute(dt);
    }

    const int result = GameMenuState::Execute(dt);
    if (m_trackOutcome)
    {
        m_outcome = GameMan::Instance()->getSkirmishOutcome();
        if (m_outcome != SkirmishOutcome::Ongoing)
            showOutcome();
    }
    return result;
}

void SkirmishGameState::showOutcome()
{
    const char* caption = m_demo ? "Dune II demo" : "";
    switch (m_outcome)
    {
        case SkirmishOutcome::Victory: caption = "Victory"; break;
        case SkirmishOutcome::Defeat: caption = "Defeat"; break;
        case SkirmishOutcome::Draw: caption = "Draw"; break;
        case SkirmishOutcome::Ongoing: break;
    }
    const bool finished = m_outcome != SkirmishOutcome::Ongoing;
    m_messageLabel->setLabel(caption);
    m_restartButton->setVisible(finished);
    m_mapWidget->setEnabled(!finished);
}

void SkirmishGameState::draw()
{
    m_mapWidget = new MapWidget();
    m_mapWidget->setMapPosition(GameMan::Instance()->getTacticalPos());
    m_backgroundFrame->addChild(m_mapWidget);
    GameMenuState::draw();

    m_restartButton = new BoringButton("Restart");
    m_restartButton->setSize(SPoint(112, 24));
    m_restartButton->setPosition(SPoint(16, 16));
    m_restartButton->setVisible(false);
    m_restartButton->onClick.connect([this] { m_restartRequested = true; });
    m_radarFrame->addChild(m_restartButton);
    showOutcome();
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
