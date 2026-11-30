#include "states/SkirmishGame.h"

#include <algorithm>
#include <cstdio>

#include "Colours.h"
#include "CampaignCheckpoint.h"
#include "states/CutSceneState2.h"
#include "states/CampaignRegionMenu.h"
#include "states/MentatInfoMenu.h"
#include <eastwood/StringFile.h>
#include "Settings.h"
#include "ResMan.h"
#include "gui2/Button.h"
#include "gui2/Frame.h"
#include "gui2/Label.h"
#include "objects/BuilderClass.h"

namespace {
constexpr const char* demoScenario = "DUNE:SCENA999.INI";

class SkirmishButton : public BoringButton
{
public:
    using BoringButton::BoringButton;

    bool handleButtonDown(uint8_t button, SPoint point) override
    {
        return button == SDL_BUTTON_LEFT && enabled() && BoringButton::handleButtonDown(button, point);
    }

    bool handleButtonUp(uint8_t button, SPoint point) override
    {
        if (button != SDL_BUTTON_LEFT || !m_pressed)
            return false;
        if (enabled() && visible())
            return BoringButton::handleButtonUp(button, point);
        cancelInput();
        return false;
    }

    void cancelInput() override
    {
        m_pressed = false;
        m_surface = m_surfNormal;
    }
};

int radarColor(TerrainClass& cell)
{
    if (cell.isMountain())
        return COLOUR_MOUNTAIN;
    if (cell.isRock())
        return COLOUR_DARKGREY;
    if (cell.isThickSpice())
        return COLOUR_THICKSPICE;
    if (cell.isSpice())
        return COLOUR_SPICE;
    return COLOUR_DESERTSAND;
}

class Radar : public Widget
{
public:
    explicit Radar(MapWidget& mapWidget) : mapWidget_(mapWidget)
    {
        setPosition(SPoint(12, 10));
        setSize(UPoint(120, 100));
    }

    void draw(Image& image, SPoint offset) override
    {
        auto* game = GameMan::Instance();
        auto* map = game->GetMap();
        if (!visible() || !map || !map->w || !map->h)
            return;

        const auto bounds = mapBounds(*map);
        const SPoint origin = offset + bounds.getPosition();
        image.fillRect(COLOUR_BLACK, Rect(offset + getPosition(), getSize()));

        const int player = game->LocalPlayer().getPlayerNumber();
        for (int y = 0; y < map->h; ++y) {
            const int top = y * bounds.h / map->h;
            const int bottom = (y + 1) * bounds.h / map->h;
            if (top == bottom)
                continue;
            for (int x = 0; x < map->w; ++x) {
                const SPoint tile(x, y);
                auto* cell = map->getCell(tile);
                const int left = x * bounds.w / map->w;
                const int right = (x + 1) * bounds.w / map->w;
                if (left == right || !cell->isExplored(player))
                    continue;

                int color = radarColor(*cell);
                const auto object = cell->getObject();
                if (object && !object->getStatus(STATUS_DESTROYED) &&
                    (object->hasAttribute(OBJECT_STRUCTURE) ||
                     (object->hasAttribute(OBJECT_UNIT) && object->getPosition() == tile)))
                    color = houseColour[object->getOwner().getColour()];
                image.fillRect(color, Rect(origin + SPoint(left, top), UPoint(right - left, bottom - top)));
            }
        }

        const auto view = mapWidget_.visibleTiles();
        if (view.w == 0 || view.h == 0)
            return;
        const int left = view.x * bounds.w / map->w;
        const int top = view.y * bounds.h / map->h;
        const int right = (view.x + view.w) * bounds.w / map->w;
        const int bottom = (view.y + view.h) * bounds.h / map->h;
        Rect outline(origin + SPoint(left, top), UPoint(std::max(1, right - left), std::max(1, bottom - top)));
        image.drawRect(outline, COLOUR_WHITE);
    }

    bool handleButtonDown(uint8_t button, SPoint point) override
    {
        const auto* map = GameMan::Instance()->GetMap();
        if (!visible() || !enabled() || !map || !map->w || !map->h ||
            (button != SDL_BUTTON_LEFT && button != SDL_BUTTON_RIGHT))
            return false;

        const auto bounds = mapBounds(*map);
        const auto local = point - bounds.getPosition();
        if (local.x < 0 || local.y < 0 || local.x >= bounds.w || local.y >= bounds.h)
            return false;

        // Invert the rounded tile boundaries used when drawing the radar.
        const int tileX = ((local.x + 1) * map->w - 1) / bounds.w;
        const int tileY = ((local.y + 1) * map->h - 1) / bounds.h;
        const SPoint tile(tileX, tileY);
        if (button == SDL_BUTTON_RIGHT)
            return mapWidget_.issueUnitOrder(tile * BLOCKSIZE + BLOCKSIZE / 2);

        mapWidget_.centerMapOn(tile);
        return true;
    }

    bool handleButtonUp(uint8_t, SPoint) override
    {
        return false;
    }

private:
    Rect mapBounds(const MapClass& map) const
    {
        const int width = std::clamp(h * map.w / map.h, 1, w);
        const int height = std::clamp(w * map.h / map.w, 1, h);
        return Rect(SPoint(x + (w - width) / 2, y + (h - height) / 2), UPoint(width, height));
    }

    MapWidget& mapWidget_;
};

}

SkirmishGameState::SkirmishGameState(HOUSETYPE house, int level, Mode mode)
    : GameMenuState(house), m_scenario(campaignScenarioPath(house, level)), m_mode(mode),
      m_scenarioNumber(level)
{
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
    if (!game->LoadScenario(m_scenario, m_house, true, m_mode == Mode::Campaign ? campaignMission(m_scenarioNumber) : 0))
        return false;

    // Maps with only one side can still serve as practice or editor maps.
    m_briefingPending = m_mode == Mode::Campaign;
    m_buildChoice = 0;
    m_shownSpice = -1;
    m_trackOutcome = m_mode == Mode::Campaign || game->getSkirmishOutcome() == SkirmishOutcome::Ongoing;
    m_outcome = SkirmishOutcome::Ongoing;
    m_paused = false;
    if (m_mode == Mode::Campaign)
        saveCampaignCheckpoint(m_house, m_scenarioNumber);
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
        updateHud();
    }

    if (m_paused || m_outcome != SkirmishOutcome::Ongoing)
    {
        if (!m_paused)
            GameMan::Instance()->Update(dt, false);
        const int result = MenuBaseState::Execute(dt);
        m_mapWidget->updateCamera(dt);
        updateProductionButton();
        return result;
    }

    const int result = GameMenuState::Execute(dt);
    m_mapWidget->updateCamera(dt);
    if (m_briefingPending) {
        m_briefingPending = false;
        mp_parent->PushState(new MentatInfoMenuState(m_house, DataCache::Instance()->getBriefingText(
            campaignMission(m_scenarioNumber), eastwood::MISSION_DESCRIPTION, m_house)));
        return result;
    }
    if (m_trackOutcome)
    {
        auto* game = GameMan::Instance();
        m_outcome = m_mode == Mode::Campaign ? game->getCampaignOutcome() : game->getSkirmishOutcome();
        if (m_outcome != SkirmishOutcome::Ongoing) {
            updateHud();
            if (m_mode == Mode::Campaign) {
                const auto text = m_outcome == SkirmishOutcome::Victory ? eastwood::MISSION_WIN : eastwood::MISSION_LOSE;
                mp_parent->PushState(new MentatInfoMenuState(m_house, DataCache::Instance()->getBriefingText(
                    campaignMission(m_scenarioNumber), text, m_house)));
            }
        } else if (m_mode == Mode::Campaign && game->campaignObjective().quota > 0 &&
                   game->LocalPlayer().getStoredSpice() != m_shownSpice)
            updateHud();
    }
    updateProductionButton();
    return result;
}

void SkirmishGameState::JustMadeInactive()
{
    if (!m_drawMenu)
        m_mapWidget->cancelInput();
    MenuBaseState::JustMadeInactive();
}

void SkirmishGameState::updateHud()
{
    std::string caption = m_demo ? "Dune II demo" : "";
    switch (m_outcome)
    {
        case SkirmishOutcome::Victory: caption = "Victory"; break;
        case SkirmishOutcome::Defeat: caption = "Defeat"; break;
        case SkirmishOutcome::Draw: caption = "Draw"; break;
        case SkirmishOutcome::Ongoing:
            if (m_paused)
                caption = "Paused";
            break;
    }
    const bool finished = m_outcome != SkirmishOutcome::Ongoing;
    if (m_mode == Mode::Campaign) {
        const auto mission = campaignMission(m_scenarioNumber);
        const auto* game = GameMan::Instance();
        m_shownSpice = game->LocalPlayer().getStoredSpice();
        if (!finished && !m_paused) {
            caption = "Mission " + std::to_string(mission);
            if (game->campaignObjective().quota > 0)
                caption += "  Spice " + std::to_string(m_shownSpice) + "/" + std::to_string(game->campaignObjective().quota);
        }
        const bool won = m_outcome == SkirmishOutcome::Victory;
        if (won && mission == 9)
            caption = "Campaign complete";
        m_restartButton->setCaption(won ? (mission == 9 ? "Finish" : "Choose region") : "Retry mission");
    }
    m_messageLabel->setLabel(caption);
    m_pauseButton->setCaption(m_paused ? "Resume" : "Pause");
    m_pauseButton->setVisible(!finished);
    m_restartButton->setVisible(finished);
    m_radar->setVisible(!finished);
    m_mapWidget->setEnabled(!finished);
    m_mapWidget->setOrdersEnabled(!finished && !m_paused);
}

void SkirmishGameState::updateProductionButton()
{
    const auto builder = m_mapWidget->getSelectedBuilder();
    const auto* recipe = builder ? builder->getUnitProduction() : nullptr;
    const bool construction = builder && !builder->constructionOptions().empty();
    m_nextBuildButton->setVisible(construction && builder->constructionOptions().size() > 1 &&
                                  m_outcome == SkirmishOutcome::Ongoing);
    m_nextBuildButton->setEnabled(!m_paused && !m_mapWidget->isPlacingBuilding());
    if ((!recipe && !construction) || m_outcome != SkirmishOutcome::Ongoing)
    {
        m_productionButton->cancelInput();
        m_productionButton->setVisible(false);
        return;
    }

    std::string caption;
    bool available = false;
    if (construction) {
        m_buildChoice %= builder->constructionOptions().size();
        const auto& plan = builder->constructionOptions()[m_buildChoice];
        available = builder->canBuild(m_buildChoice) && !m_mapWidget->isPlacingBuilding();
        caption = m_mapWidget->isPlacingBuilding() ? "Place on rock" : plan.structure + " " + std::to_string(plan.cost);
    }
    else if (builder->isExitBlocked())
        caption = "Exit blocked";
    else if (builder->isProducingUnit())
        caption = "Training...";
    else if (!builder->canProduceUnit())
        caption = "Need " + std::to_string(recipe->cost) + " cr";
    else {
        caption = std::string(recipe->unit) + " " + std::to_string(recipe->cost);
        available = true;
    }

    if (caption != m_productionButton->getCaption())
        m_productionButton->setCaption(caption);
    m_productionButton->setEnabled(!m_paused && available);
    m_productionButton->setVisible(true);
}

void SkirmishGameState::draw()
{
    m_mapWidget = new MapWidget();
    m_mapWidget->setMapPosition(GameMan::Instance()->getTacticalPos());
    m_backgroundFrame->addChild(m_mapWidget);
    GameMenuState::draw();
    m_radar = new Radar(*m_mapWidget);
    m_radarFrame->addChild(m_radar);

    m_pauseButton = new SkirmishButton("Pause");
    m_pauseButton->setSize(SPoint(82, 24));
    m_pauseButton->onClick.connect([this] {
        m_paused = !m_paused;
        updateHud();
        updateProductionButton();
    });
    m_topFrame->addChild(m_pauseButton);

    m_productionButton = new SkirmishButton("");
    m_productionButton->setSize(SPoint(98, 24));
    m_productionButton->setVisible(false);
    m_productionButton->onClick.connect([this] {
        const auto builder = m_mapWidget->getSelectedBuilder();
        if (!m_paused && m_outcome == SkirmishOutcome::Ongoing && builder) {
            if (builder->canBuild(m_buildChoice))
                m_mapWidget->beginBuildingPlacement(builder->getObjectID(), m_buildChoice);
            else
                builder->queueUnit(GameMan::Instance()->LocalPlayer());
        }
        updateProductionButton();
    });
    m_topFrame->addChild(m_productionButton);

    m_nextBuildButton = new SkirmishButton("Next building");
    m_nextBuildButton->setSize(SPoint(124, 20));
    m_nextBuildButton->setPosition(SPoint(8, 0));
    m_nextBuildButton->setVisible(false);
    m_nextBuildButton->onClick.connect([this] {
        ++m_buildChoice;
        updateProductionButton();
    });
    m_sideBarFrame->addChild(m_nextBuildButton);

    m_restartButton = new SkirmishButton("Restart");
    m_restartButton->setSize(SPoint(112, 24));
    m_restartButton->setPosition(SPoint(16, 16));
    m_restartButton->setVisible(false);
    m_restartButton->onClick.connect([this] {
        if (m_mode == Mode::Campaign && m_outcome == SkirmishOutcome::Victory) {
            const int mission = campaignMission(m_scenarioNumber);
            if (mission == 9) {
                static constexpr const char* finales[] = {"atreides_finale", "ordos_finale", "harkonnen_finale"};
                auto* finale = new CutSceneState(finales[m_house]);
                saveCampaignCheckpoint(m_house, 0);
                PopState();
                mp_parent->PushState(finale);
            } else {
                mp_parent->PushState(new CampaignRegionMenu(m_house, mission, [this](int next) {
                    m_scenarioNumber = next;
                    m_scenario = campaignScenarioPath(m_house, next);
                    m_restartRequested = true;
                }));
                if (mission == 4 || mission == 8)
                    mp_parent->PushState(new CutSceneState(m_house, mission));
            }
        } else
            m_restartRequested = true;
    });
    m_radarFrame->addChild(m_restartButton);
    updateHud();
}

void SkirmishGameState::resize()
{
    GameMenuState::resize();

    const UPoint resolution = set->GetResolution();
    const UPoint position(0, m_topFrame->getSize().y);
    m_pauseButton->setPosition(SPoint(resolution.x - 94, position.y - 26));
    m_productionButton->setPosition(SPoint(12, position.y - 26));
    const MapClass* map = GameMan::Instance()->GetMap();
    const int width = std::max(0, static_cast<int>(resolution.x) - m_sideBarFrame->getSize().x);
    const int height = std::max(0, static_cast<int>(resolution.y) - position.y);

    m_mapWidget->setPosition(position);
    m_mapWidget->setSize(UPoint(std::min(width, map->w * BLOCKSIZE),
                                std::min(height, map->h * BLOCKSIZE)));
}
