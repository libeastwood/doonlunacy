#include "states/SkirmishGame.h"
#include "BattleObserver.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <utility>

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

    bool handleButtonUp(uint8_t button, SPoint point, uint8_t clicks) override
    {
        if (button != SDL_BUTTON_LEFT || !m_pressed)
            return false;
        if (enabled() && visible())
            return BoringButton::handleButtonUp(button, point, clicks);
        cancelInput();
        return false;
    }

    void cancelInput() override
    {
        m_pressed = false;
        m_surface = m_surfNormal;
    }
};

struct SidebarOrderTarget {
    std::shared_ptr<BuilderClass> builder;
    std::size_t plan;
    const UnitProduction* training;
    bool held;
    bool placing;

    bool operator==(const SidebarOrderTarget&) const = default;
};

class SidebarOrderButton : public SkirmishButton
{
public:
    SidebarOrderButton(const char* caption, std::function<SidebarOrderTarget()> target,
                       std::function<void()> rightClick = {})
        : SkirmishButton(caption), target_(std::move(target)), rightClick_(std::move(rightClick)) {}

    bool handleButtonDown(uint8_t button, SPoint point) override
    {
        if (button != SDL_BUTTON_LEFT && !(button == SDL_BUTTON_RIGHT && rightClick_))
            return false;
        if (!BoringButton::handleButtonDown(button, point))
            return false;
        pressedButton_ = button;
        pressedTarget_ = target_();
        return true;
    }

    bool handleButtonUp(uint8_t button, SPoint point, uint8_t clicks) override
    {
        if (!m_pressed || button != pressedButton_)
            return false;
        const bool activate = visible() && enabled() && contains(point) && *pressedTarget_ == target_();
        cancelInput();
        if (activate) {
            if (button == SDL_BUTTON_RIGHT)
                rightClick_();
            else
                onClick();
        }
        return contains(point);
    }

    void cancelInput() override
    {
        pressedTarget_.reset();
        SkirmishButton::cancelInput();
    }

private:
    std::function<SidebarOrderTarget()> target_;
    std::function<void()> rightClick_;
    std::optional<SidebarOrderTarget> pressedTarget_;
    uint8_t pressedButton_ = 0;
};

class SkirmishMap : public MapWidget
{
public:
    explicit SkirmishMap(std::function<bool(SDL_Keycode)> shortcut)
        : MapWidget(true), shortcut_(std::move(shortcut)) {}

    bool handleKeyDown(KeyInput* key) override
    {
        constexpr auto modifiers = SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI | SDL_KMOD_SHIFT;
        return (!(key->mod & modifiers) && shortcut_(key->sym)) || MapWidget::handleKeyDown(key);
    }

private:
    std::function<bool(SDL_Keycode)> shortcut_;
};

class BuildScrollArea : public Widget
{
public:
    explicit BuildScrollArea(std::function<bool(int64_t)> scroll) : scroll_(std::move(scroll)) {}

    bool handleMotion(SPoint) override { return false; }
    bool handleButtonDown(uint8_t, SPoint) override { return false; }
    bool handleButtonUp(uint8_t, SPoint, uint8_t) override { return false; }

    bool handleWheel(int64_t steps, SPoint point) override
    {
        return contains(point) && scroll_(steps);
    }

private:
    std::function<bool(int64_t)> scroll_;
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

    bool handleButtonUp(uint8_t, SPoint, uint8_t clicks) override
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

SkirmishGameState::SkirmishGameState(HOUSETYPE house, int level, Mode mode, CityDifficulty difficulty)
    : GameMenuState(house), m_scenario(mode == Mode::CityCampaign ? cityCampaignPath(level) : campaignScenarioPath(house, level)), m_mode(mode),
      m_cityDifficulty(difficulty), m_scenarioNumber(level)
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
    if (!game->LoadScenario(m_scenario, m_house, true, m_mode == Mode::Campaign ? campaignMission(m_scenarioNumber) : 0,
                            cityGame(), m_cityDifficulty))
        return false;

    if (cityGame()) {
        game->setCityPlaneBuildTime(Settings::Instance()->cityPlaneBuildTime());
        game->setCityPlanePurchase(Settings::Instance()->cityPlanePurchase());
        game->setCityPlaneFreePerAirport(Settings::Instance()->cityPlaneFreePerAirport());
    }

    // Maps with only one side can still serve as practice or editor maps.
    m_briefingPending = m_mode == Mode::Campaign || m_mode == Mode::CityCampaign;
    m_buildChoices.clear();
    m_shownSpice = -1;
    m_trackOutcome = m_briefingPending || (m_mode == Mode::Skirmish && game->getSkirmishOutcome() == SkirmishOutcome::Ongoing);
    m_outcome = SkirmishOutcome::Ongoing;
    m_paused = false;
    if (m_mode == Mode::Campaign)
        saveCampaignCheckpoint(m_house, m_scenarioNumber);
    if (m_mode == Mode::CityCampaign)
        saveCityCheckpoint(m_scenarioNumber, m_cityDifficulty);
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
        if (m_fundingButton)
            m_fundingButton->setCaption("Police 100%");
        updateHud();
    }

    // The pause command must be consumed even while the simulation is paused.
    const bool wasPaused = m_paused;
    BattleObserver::beforeBattleTick(*GameMan::Instance(), m_drawMenu ? nullptr : m_mapWidget,
        !m_drawMenu && !m_demo && !m_briefingPending && !cityGame() &&
        m_mapWidget && !m_mapWidget->isPlacingBuilding() && m_outcome == SkirmishOutcome::Ongoing,
        m_paused, m_mode == Mode::Campaign, m_house, m_scenarioNumber);
    if (m_paused != wasPaused) {
        updateHud();
        updateProductionButton();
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
        auto text = m_mode == Mode::CityCampaign ? GameMan::Instance()->cityBriefing :
            DataCache::Instance()->getBriefingText(campaignMission(m_scenarioNumber), eastwood::MISSION_DESCRIPTION, m_house);
        mp_parent->PushState(new MentatInfoMenuState(m_house, text));
        return result;
    }
    if (cityGame() && GameMan::Instance()->cityCaption(m_mapWidget->cityHudPage()) != m_cityCaption)
        updateHud();
    if (m_trackOutcome)
    {
        auto* game = GameMan::Instance();
        if (m_mode == Mode::CityCampaign)
            m_outcome = game->cityMissionOutcome();
        else
            m_outcome = m_mode == Mode::Campaign ? game->getCampaignOutcome() : game->getSkirmishOutcome();
        if (m_outcome != SkirmishOutcome::Ongoing) {
            updateHud();
            if (m_mode == Mode::CityCampaign) {
                mp_parent->PushState(new MentatInfoMenuState(m_house, m_outcome == SkirmishOutcome::Victory ?
                                                             game->cityVictory : game->cityDefeat));
            } else if (m_mode == Mode::Campaign) {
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
    BattleObserver::reset();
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
    if (cityGame()) {
        if (m_mode == Mode::CityCampaign)
            m_restartButton->setCaption(m_outcome == SkirmishOutcome::Victory ?
                                         (m_scenarioNumber == 10 ? "Finish" : "Next mission") : "Retry mission");
        m_cityCaption = GameMan::Instance()->cityCaption(m_mapWidget->cityHudPage());
        if (!m_paused && !finished)
            caption = m_cityCaption;
    }
    m_messageLabel->setLabel(caption);
    m_pauseButton->setCaption(m_paused ? "Resume (F6)" : "Pause (F6)");
    m_pauseButton->setVisible(!finished);
    m_restartButton->setVisible(finished);
    m_radar->setVisible(!finished);
    m_mapWidget->setEnabled(!finished);
    m_mapWidget->setOrdersEnabled(!finished && !m_paused, !finished && m_paused);
}

std::size_t SkirmishGameState::buildChoice(const BuilderClass& builder) const
{
    const auto choice = m_buildChoices.find(builder.getObjectID());
    return choice == m_buildChoices.end() ? 0 : choice->second;
}

bool SkirmishGameState::cycleBuildChoice(int64_t steps)
{
    const auto builder = m_mapWidget->getSelectedBuilder();
    if (!builder || builder->isProducingUnit() || m_paused || m_mapWidget->isPlacingBuilding() ||
        m_outcome != SkirmishOutcome::Ongoing)
        return false;
    const auto count = builder->constructionOptions().empty() ? builder->unitOptions().size() :
                                                               builder->constructionOptions().size();
    if (count <= 1)
        return false;

    const auto size = static_cast<int64_t>(count);
    const auto current = static_cast<int64_t>(buildChoice(*builder));
    m_buildChoices[builder->getObjectID()] = (current + steps % size + size) % size;
    updateProductionButton();
    return true;
}

void SkirmishGameState::updateBuildingShortcuts()
{
    if (!cityGame())
        return;

    m_buildingTargets.fill(std::nullopt);
    if (m_outcome == SkirmishOutcome::Ongoing && !m_mapWidget->hasSelection() &&
        !m_mapWidget->inCockpit() && !m_mapWidget->isPlacingBuilding()) {
        auto& game = *GameMan::Instance();
        bool factoryBusy = false;
        bool airportAvailable = false;
        for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group) {
            if (!(group->first & OBJECT_STRUCTURE))
                continue;
            for (const auto& [id, object] : group->second) {
                if (object->getOwner() != game.LocalPlayer() || object->getStatus(STATUS_DESTROYED))
                    continue;
                if (object->getObjectName() == "Airport") {
                    const auto* airport = dynamic_cast<const BuilderClass*>(object.get());
                    const bool available = airport && !airport->isProducingUnit() && airport->canProduceUnit();
                    if (!m_buildingTargets[Airport] || (!airportAvailable && available)) {
                        m_buildingTargets[Airport] = id;
                        airportAvailable = available;
                    }
                    continue;
                }
                if (!object->hasAttribute(OBJECT_BUILDER))
                    continue;
                const auto& builder = static_cast<const BuilderClass&>(*object);
                if (!builder.constructionOptions().empty() && !m_buildingTargets[Yard])
                    m_buildingTargets[Yard] = id;
                if (!builder.unitOptions().empty() &&
                    (!m_buildingTargets[Factory] || (factoryBusy && !builder.isProducingUnit()))) {
                    m_buildingTargets[Factory] = id;
                    factoryBusy = builder.isProducingUnit();
                }
            }
        }
    }

    for (std::size_t index = 0; index < m_buildingShortcuts.size(); ++index)
        m_buildingShortcuts[index]->setVisible(m_buildingTargets[index].has_value());
}

void SkirmishGameState::updateProductionButton()
{
    updateBuildingShortcuts();
    if (m_overlayButton && m_overlayButton->getCaption() != m_mapWidget->cityOverlayName())
        m_overlayButton->setCaption(m_mapWidget->cityOverlayName());
    if (m_formationButton && m_formationButton->getCaption() != m_mapWidget->formationName())
        m_formationButton->setCaption(m_mapWidget->formationName());
    if (m_mapWidget->inCockpit() || m_mapWidget->canToggleCockpit()) {
        m_cancelBuildButton->setVisible(false);
        if (m_holdTrainingButton)
            m_holdTrainingButton->setVisible(false);
        m_previousBuildButton->setVisible(false);
        m_nextBuildButton->setVisible(false);
        const char* caption = m_mapWidget->inCockpit() ? "Return (P)" : "Pilot (P)";
        if (m_productionButton->getCaption() != caption)
            m_productionButton->setCaption(caption);
        m_productionButton->setVisible(true);
        m_productionButton->setEnabled(true);
        return;
    }
    const auto builder = m_mapWidget->getSelectedBuilder();
    const bool construction = builder && !builder->constructionOptions().empty();
    const auto count = !builder ? 0 : construction ? builder->constructionOptions().size() : builder->unitOptions().size();
    const auto choice = builder ? buildChoice(*builder) : 0;
    const auto* recipe = builder && !construction ? builder->getUnitProduction(choice) : nullptr;
    const bool ongoing = m_outcome == SkirmishOutcome::Ongoing;
    const bool producing = builder && !construction && builder->isProducingUnit();
    const bool placing = m_mapWidget->isPlacingBuilding();
    const bool showHold = m_holdTrainingButton && producing && ongoing && builder->canHoldTraining();
    const int cancelWidth = showHold ? 60 : 124;
    if (m_cancelBuildButton->w != cancelWidth) {
        m_cancelBuildButton->cancelInput();
        m_cancelBuildButton->setPosition(SPoint(showHold ? 72 : 8, 22));
        m_cancelBuildButton->setSize(SPoint(cancelWidth, 20));
    }
    if (m_holdTrainingButton) {
        m_holdTrainingButton->setVisible(showHold);
        m_holdTrainingButton->setEnabled(!m_paused);
        if (showHold) {
            const char* caption = builder->trainingHeld() ? "Resume" : "Hold";
            if (m_holdTrainingButton->getCaption() != caption)
                m_holdTrainingButton->setCaption(caption);
        }
    }
    const char* cancelCaption = showHold ? "Cancel" : placing ? "Cancel placement" : "Cancel training";
    if (m_cancelBuildButton->getCaption() != cancelCaption)
        m_cancelBuildButton->setCaption(cancelCaption);
    m_cancelBuildButton->setVisible((placing || producing) && ongoing);
    m_cancelBuildButton->setEnabled(!m_paused);
    for (auto* button : {m_previousBuildButton, m_nextBuildButton}) {
        button->setVisible(count > 1 && ongoing && !producing && !placing);
        button->setEnabled(!m_paused);
    }
    if ((!recipe && !construction) || m_outcome != SkirmishOutcome::Ongoing)
    {
        m_productionButton->cancelInput();
        m_productionButton->setVisible(false);
        return;
    }

    std::string caption;
    bool available = false;
    if (construction) {
        const auto& plan = builder->constructionOptions()[choice];
        available = placing ? cityGame() : builder->canBuild(choice);
        if (m_mapWidget->isLayingRoad())
            caption = "Lay road";
        else if (placing)
            caption = plan.structure.ends_with(" Zone") ? "Place zone" : "Place on rock";
        else
            caption = plan.structure + " " + std::to_string(plan.cost);
    }
    else if (builder->isExitBlocked())
        caption = "Exit blocked";
    else if (const auto* queued = builder->queuedUnit()) {
        caption = queued->unit + " " + std::to_string(builder->productionPercent()) + "%";
        available = showHold;
    }
    else if (const auto* reason = builder->airportOrderBlock())
        caption = reason;
    else if (!builder->hasPrerequisite(*recipe))
        caption = "Need " + recipe->prerequisite;
    else if (!builder->canProduceUnit(choice))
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
    m_mapWidget = new SkirmishMap([this](SDL_Keycode key) {
        if ((key == SDLK_F6 || key == SDLK_PAUSE) && m_outcome == SkirmishOutcome::Ongoing) {
            m_pauseButton->onClick();
            return true;
        }
        if (key == SDLK_P && cityGame() && !m_paused && m_outcome == SkirmishOutcome::Ongoing) {
            const auto yard = m_mapWidget->getSelectedBuilder();
            if (yard && !yard->constructionOptions().empty()) {
                m_productionButton->onClick();
                return true;
            }
        }
        if (key == SDLK_O && !m_demo) {
            m_optionsButton->onClick();
            return true;
        }
        return false;
    });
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

    const auto orderTarget = [this] {
        auto builder = m_mapWidget->getSelectedBuilder();
        return SidebarOrderTarget{builder, builder ? buildChoice(*builder) : 0,
            builder ? builder->queuedUnit() : nullptr, builder && builder->trainingHeld(),
            m_mapWidget->isPlacingBuilding()};
    };
    const auto rightClickOrder = [this] {
        const auto builder = m_mapWidget->getSelectedBuilder();
        if (!m_paused && m_outcome == SkirmishOutcome::Ongoing && builder && builder->canHoldTraining()) {
            auto& player = GameMan::Instance()->LocalPlayer();
            if (builder->trainingHeld())
                builder->cancelUnitProduction(player);
            else
                builder->setTrainingHeld(player, true);
            updateProductionButton();
        }
    };
    m_productionButton = cityGame() ? new SidebarOrderButton("", orderTarget, rightClickOrder)
                                    : new SidebarOrderButton("", orderTarget);
    m_productionButton->setSize(SPoint(124, 20));
    m_productionButton->setPosition(SPoint(8, 0));
    m_productionButton->setVisible(false);
    m_productionButton->onClick.connect([this] {
        if (m_mapWidget->toggleCockpit()) {
            updateProductionButton();
            return;
        }
        const auto builder = m_mapWidget->getSelectedBuilder();
        if (!m_paused && m_outcome == SkirmishOutcome::Ongoing && builder) {
            const auto choice = buildChoice(*builder);
            if (cityGame() && m_mapWidget->isPlacingBuilding())
                m_mapWidget->cancelBuildingPlacement();
            else if (cityGame() && builder->trainingHeld())
                builder->setTrainingHeld(GameMan::Instance()->LocalPlayer(), false);
            else if (builder->canBuild(choice))
                m_mapWidget->beginBuildingPlacement(builder->getObjectID(), choice);
            else if (builder->constructionOptions().empty())
                builder->queueUnit(GameMan::Instance()->LocalPlayer(), choice);
        }
        updateProductionButton();
    });
    m_sideBarFrame->addChild(m_productionButton);

    auto addCycleButton = [this](const char* caption, int x, bool backwards) {
        auto* button = new SkirmishButton(caption);
        button->setSize(SPoint(60, 20));
        button->setPosition(SPoint(x, 22));
        button->setVisible(false);
        button->onClick.connect([this, backwards] { cycleBuildChoice(backwards ? -1 : 1); });
        m_sideBarFrame->addChild(button);
        return button;
    };
    m_previousBuildButton = addCycleButton("Previous", 8, true);
    m_nextBuildButton = addCycleButton("Next", 72, false);
    auto* buildScrollArea = new BuildScrollArea([this](int64_t steps) { return cycleBuildChoice(-steps); });
    buildScrollArea->setPosition(SPoint(8, 0));
    buildScrollArea->setSize(SPoint(124, 42));
    m_sideBarFrame->addChild(buildScrollArea);

    m_cancelBuildButton = new SidebarOrderButton("Cancel training", orderTarget);
    m_cancelBuildButton->setSize(SPoint(124, 20));
    m_cancelBuildButton->setPosition(SPoint(8, 22));
    m_cancelBuildButton->setVisible(false);
    m_cancelBuildButton->onClick.connect([this] {
        if (m_paused || m_outcome != SkirmishOutcome::Ongoing)
            return;
        if (m_mapWidget->isPlacingBuilding())
            m_mapWidget->cancelBuildingPlacement();
        else if (const auto builder = m_mapWidget->getSelectedBuilder())
            builder->cancelUnitProduction(GameMan::Instance()->LocalPlayer());
        updateProductionButton();
    });
    m_sideBarFrame->addChild(m_cancelBuildButton);

    if (cityGame()) {
        m_holdTrainingButton = new SidebarOrderButton("Hold", orderTarget);
        m_holdTrainingButton->setSize(SPoint(60, 20));
        m_holdTrainingButton->setPosition(SPoint(8, 22));
        m_holdTrainingButton->setVisible(false);
        m_holdTrainingButton->onClick.connect([this] {
            if (m_paused || m_outcome != SkirmishOutcome::Ongoing)
                return;
            if (const auto builder = m_mapWidget->getSelectedBuilder())
                builder->setTrainingHeld(GameMan::Instance()->LocalPlayer(), !builder->trainingHeld());
            updateProductionButton();
        });
        m_sideBarFrame->addChild(m_holdTrainingButton);

        const auto addShortcut = [this](BuildingShortcut type, const char* caption, SPoint position, int width) {
            auto* button = new SkirmishButton(caption);
            button->setPosition(position);
            button->setSize(SPoint(width, 20));
            button->setVisible(false);
            button->onClick.connect([this, type] {
                if (m_buildingTargets[type] && !m_mapWidget->hasSelection()) {
                    m_mapWidget->selectLocalStructure(*m_buildingTargets[type]);
                    updateProductionButton();
                }
            });
            m_buildingShortcuts[type] = button;
            m_sideBarFrame->addChild(button);
        };
        addShortcut(Yard, "Construction Yard", {8, 0}, 124);
        addShortcut(Factory, "Factory", {8, 22}, 60);
        addShortcut(Airport, "Airport", {72, 22}, 60);

        const auto taxButton = [this](const char* label, int x, int delta) {
            auto* button = new SkirmishButton(label);
            button->setSize(SPoint(58, 20));
            button->setPosition(SPoint(x, 44));
            button->onClick.connect([this, delta] {
                GameMan::Instance()->changeCityTax(delta);
                updateHud();
            });
            m_sideBarFrame->addChild(button);
        };
        taxButton("Tax -", 8, -1);
        taxButton("Tax +", 74, 1);
        m_fundingButton = new SkirmishButton("Police 100%");
        m_fundingButton->setSize(SPoint(124, 20));
        m_fundingButton->setPosition(SPoint(8, 66));
        m_fundingButton->onClick.connect([this] {
            auto* game = GameMan::Instance();
            game->changePoliceFunding(game->policeFunding() == 0 ? 100 : -25);
            m_fundingButton->setCaption("Police " + std::to_string(game->policeFunding()) + "%");
        });
        m_sideBarFrame->addChild(m_fundingButton);
        m_overlayButton = new SkirmishButton("Map");
        m_overlayButton->setSize(SPoint(124, 20));
        m_overlayButton->setPosition(SPoint(8, 88));
        m_overlayButton->onClick.connect([this] { m_overlayButton->setCaption(m_mapWidget->cycleCityOverlay()); });
        m_sideBarFrame->addChild(m_overlayButton);
        m_formationButton = new SkirmishButton(m_mapWidget->formationName());
        m_formationButton->setSize(SPoint(124, 20));
        m_formationButton->setPosition(SPoint(8, 110));
        m_formationButton->onClick.connect([this] { m_mapWidget->cycleFormation(); });
        m_sideBarFrame->addChild(m_formationButton);
    }

    m_restartButton = new SkirmishButton("Restart");
    m_restartButton->setSize(SPoint(112, 24));
    m_restartButton->setPosition(SPoint(16, 16));
    m_restartButton->setVisible(false);
    m_restartButton->onClick.connect([this] {
        if (m_mode == Mode::CityCampaign && m_outcome == SkirmishOutcome::Victory) {
            if (m_scenarioNumber == 10) {
                saveCityCheckpoint(1, m_cityDifficulty);
                PopState();
            } else {
                m_scenario = cityCampaignPath(++m_scenarioNumber);
                m_restartRequested = true;
            }
        } else if (m_mode == Mode::Campaign && m_outcome == SkirmishOutcome::Victory) {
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
    const MapClass* map = GameMan::Instance()->GetMap();
    const int width = std::max(0, static_cast<int>(resolution.x) - m_sideBarFrame->getSize().x);
    const int height = std::max(0, static_cast<int>(resolution.y) - position.y);

    m_mapWidget->setPosition(position);
    m_mapWidget->setSize(UPoint(std::min(width, map->w * BLOCKSIZE),
                                std::min(height, map->h * BLOCKSIZE)));
}
