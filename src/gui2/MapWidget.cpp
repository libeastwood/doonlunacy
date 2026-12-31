#include "BattleObserver.h"
#include "LiveGraphics.h"
#include <algorithm>
#include <set>
#include <stack>
#include <bit>
#include "Network/MatchOrders.h"

#include "Application.h"
#include "Colours.h"
#include "FontManager.h"
#include "GameMan.h"
#include "Gfx.h"
#include "Log.h"
#include "MapGenerator.h"
#include "TerrainClass.h"

#include "gui2/MapWidget.h"
#include "gui2/CockpitView.h"
#include "objects/BuilderClass.h"
#include "objects/StructureClass.h"
#include "objects/UnitClass.h"

namespace {

enum ScrollKey : uint8_t {
    ScrollLeft = 1,
    ScrollRight = 2,
    ScrollUp = 4,
    ScrollDown = 8,
};

uint8_t scrollKey(SDL_Keycode key)
{
    switch (key) {
    case SDLK_LEFT: return ScrollLeft;
    case SDLK_RIGHT: return ScrollRight;
    case SDLK_UP: return ScrollUp;
    case SDLK_DOWN: return ScrollDown;
    default: return 0;
    }
}

int tileDistanceSquared(SPoint first, SPoint second)
{
    const int dx = first.x - second.x;
    const int dy = first.y - second.y;
    return dx * dx + dy * dy;
}

bool isExplored(MapClass& map, SPoint tile, const PlayerClass& player)
{
    return map.cellExists(tile) && map.getCell(tile)->isExplored(player.getPlayerNumber());
}

}

MapWidget::MapWidget(bool allowPilot) : m_allowPilot(allowPilot)
{
    BattleObserver::reset();
    m_view = SPoint(0, 0);
    m_edgeScroll = SPoint(0, 0);
    m_mouseButtonDown = false;
    m_modPressed = static_cast<KeyModifiers>(0);

}

bool MapWidget::submit(const PlayerOrder& order)
{
    return sendOrder ? sendOrder(order) : applyPlayerOrder(*GameMan::Instance(), order);
}

MapWidget::~MapWidget()
{
}

bool MapWidget::handleMotion(SPoint p)
{
    m_pointer = contains(p) ? std::optional(p) : std::nullopt;
    m_edgeScroll = SPoint(0, 0);
    if (!m_pilot.expired()) {
        if (m_dragX) {
            m_pilotHeading = std::remainder(m_pilotHeading + (p.x - *m_dragX) * .009f, 2.f * float(M_PI));
            m_dragX = p.x;
        }
        return contains(p);
    }
    if (m_panAnchor) {
        const auto delta = (*m_panAnchor - p) / BLOCKSIZE;
        const auto before = m_view;
        m_view += delta;
        updateCamera(0);
        const auto moved = m_view - before;
        m_panAnchor->x = moved.x == delta.x ? m_panAnchor->x - moved.x * BLOCKSIZE : p.x;
        m_panAnchor->y = moved.y == delta.y ? m_panAnchor->y - moved.y * BLOCKSIZE : p.y;
        return true;
    }
    if (isLayingRoad() && m_buildingPlacement->stroke) {
        if (contains(p))
            paintRoadTo((p - getPosition()) / BLOCKSIZE + m_view);
        return true;
    }
    if (m_mouseButtonDown) {
        m_selectEnd = p;
        return false;
    }

    const auto* map = GameMan::Instance()->GetMap();
    if (map && contains(p)) {
        const auto view = visibleTiles();
        m_edgeScroll.x = (p.x > x + w - 10 && view.x + view.w < map->w) -
                         (p.x < x + 10 && view.x > 0);
        m_edgeScroll.y = (p.y > y + h - 10 && view.y + view.h < map->h) -
                         (p.y < y + 10 && view.y > 0);
    }

    Cursor cursor = CURSOR_NORMAL;
    if (m_edgeScroll.x)
        cursor = m_edgeScroll.x > 0 ? CURSOR_RIGHT : CURSOR_LEFT;
    else if (m_edgeScroll.y)
        cursor = m_edgeScroll.y > 0 ? CURSOR_DOWN : CURSOR_UP;
    Application::Instance()->SetCursor(cursor);
    return cursor != CURSOR_NORMAL;
}

void MapWidget::cancelInput()
{
    m_pointer.reset();
    if (BattleObserver::preserveCockpit()) neutralExternalPilot();
    else leaveCockpit();
    m_panAnchor.reset();
    m_buildingPlacement.reset();
    m_edgeScroll = SPoint(0, 0);
    m_mouseButtonDown = false;
    releaseKeyboard();
    m_scrollRemainder = 0;
    Application::Instance()->SetCursor(CURSOR_NORMAL);
}

void MapWidget::releaseKeyboard()
{
    m_scrollKeys = 0;
    m_modPressed = static_cast<KeyModifiers>(0);
}

bool MapWidget::handleKeyDown(KeyInput* key)
{
    m_modPressed = key->mod;
    if (!m_pilot.expired()) {
        if (key->sym == SDLK_P || key->sym == SDLK_ESCAPE)
            leaveCockpit();
        else if (m_ordersEnabled) {
            if (key->sym == SDLK_SPACE)
                m_trigger = true;
            else
                m_scrollKeys |= scrollKey(key->sym);
        }
        return true;
    }
    if (key->sym == SDLK_P)
        return toggleCockpit();
    if (enabled() && GameMan::Instance()->isCityGame() && (key->mod & KeyModShift) &&
        key->sym >= SDLK_1 && key->sym <= SDLK_8) {
        m_overlay = static_cast<Overlay>(key->sym - SDLK_1);
        return true;
    }
    if (key->sym >= SDLK_0 && key->sym <= SDLK_9) {
        if (enabled() && GameMan::Instance()->GetMap())
            useControlGroup(key->sym - SDLK_0, key->mod);
        return true;
    }
    if (const auto scroll = scrollKey(key->sym)) {
        m_scrollKeys |= scroll;
        return true;
    }
    switch (key->sym)
    {
        case SDLK_R:
            if (enabled() && m_ordersEnabled && GameMan::Instance()->isCityGame() && (key->mod & KeyModShift)) {
                if (isLayingRoad()) {
                    m_buildingPlacement.reset();
                    return true;
                }
                const auto yard = getSelectedBuilder();
                if (yard) {
                    const auto& options = yard->constructionOptions();
                    for (std::size_t i = 0; i < options.size(); ++i)
                        if (options[i].structure == "Road") {
                            beginBuildingPlacement(yard->getObjectID(), i);
                            return true;
                        }
                }
            }
            return false;
        case SDLK_C:
        case SDLK_B:
            if (enabled() && GameMan::Instance()->isCityGame() && (key->mod & KeyModShift)) {
                const int page = key->sym == SDLK_C ? 1 : 2;
                m_cityHudPage = m_cityHudPage == page ? 0 : page;
                return true;
            }
            return false;
        case SDLK_G:
        case SDLK_F:
            if (key->sym == SDLK_F && enabled() && GameMan::Instance()->isCityGame() &&
                (key->mod & KeyModCtrl) && (key->mod & KeyModShift)) {
                cycleFormation();
                return true;
            }
            if (enabled() && GameMan::Instance()->isCityGame() && !isPlacingBuilding() &&
                !(key->mod & (KeyModCtrl | KeyModShift | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
                selectNextBuilder(key->sym == SDLK_G);
                return true;
            }
            return false;
        case SDLK_A:
        case SDLK_T:
            if (!enabled() || !GameMan::Instance()->GetMap() ||
                (key->sym == SDLK_A && !(key->mod & KeyModCtrl)))
                return false;
            selectMatchingUnits(key->sym == SDLK_A, key->mod & KeyModCtrl);
            return true;
        case SDLK_D:
            if (!enabled() || !m_ordersEnabled || m_selectedList.size() != 1)
                return false;
            if (!GameMan::Instance()->isLocalCityMCV(m_selectedList.begin()->second) ||
                !submit({OrderKind::Deploy, m_selectedList.begin()->first}))
                return false;
            // Network deployment replaces the MCV when the turn executes.
            pruneSelection();
            return true;
        case SDLK_S:
            if (enabled() && m_ordersEnabled) {
                pruneSelection();
                for (const auto& [id, object] : m_selectedList)
                    if ((object->getOwner() == GameMan::Instance()->LocalPlayer()) && object->hasAttribute(OBJECT_UNIT))
                        submit({OrderKind::Stop, id});
            }
            return true;
        case PrintScreenKey:
            if (GameMan::Instance()->GetMap())
                GameMan::Instance()->TakeMapScreenshot();
            return true;
        case SDLK_ESCAPE:
            if (isPlacingBuilding()) {
                if (m_ordersEnabled)
                    cancelBuildingPlacement();
            } else
                Application::Instance()->RootState()->PopState();
            return true;
        default:
            return false;
    }
}

bool MapWidget::handleKeyUp(KeyInput* key)
{
    m_modPressed = key->mod;
    if (key->sym == SDLK_SPACE)
        m_trigger = false;
    m_scrollKeys &= ~scrollKey(key->sym);
    return true;
}

void MapWidget::clearSelection()
{
    for (auto& entry : m_selectedList)
        entry.second->clearStatus(STATUS_SELECTED);
    m_selectedList.clear();
}

namespace {
bool isOwnedUnit(const ObjectPtr& object, const PlayerClass& player)
{
    return object && object->hasAttribute(OBJECT_UNIT) && object->getOwner() == player &&
           object->getStatus(STATUS_ACTIVE) &&
           !object->getStatus(STATUS_DESTROYED | STATUS_PICKEDUP);
}
}

void MapWidget::replaceSelection(ObjectMap selection)
{
    for (const auto& [id, object] : m_selectedList)
        if (!selection.contains(id))
            object->clearStatus(STATUS_SELECTED);
    for (const auto& [id, object] : selection)
        if (!m_selectedList.contains(id))
            object->setStatus(STATUS_SELECTED);
    m_selectedList = std::move(selection);
}

void MapWidget::selectNextBuilder(bool yard)
{
    auto& game = *GameMan::Instance();
    ObjectMap candidates;
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group) {
        if (!(group->first & OBJECT_BUILDER))
            continue;
        for (const auto& [id, object] : group->second) {
            if (object->getOwner() != game.LocalPlayer() || object->getStatus(STATUS_DESTROYED))
                continue;
            const auto& builder = static_cast<const BuilderClass&>(*object);
            if (yard ? builder.getObjectName() == "Const Yard" : !builder.unitOptions().empty() && builder.getObjectName() != "Airport")
                candidates.emplace(id, object);
        }
    }
    if (candidates.empty())
        return;
    auto next = candidates.begin();
    if (m_selectedList.size() == 1 && candidates.contains(m_selectedList.begin()->first)) {
        next = candidates.upper_bound(m_selectedList.begin()->first);
        if (next == candidates.end())
            next = candidates.begin();
    }
    replaceSelection({*next});
    centerMapOn(next->second->getPosition());
}

void MapWidget::selectMatchingUnits(bool combat, bool wholeMap)
{
    auto* game = GameMan::Instance();
    const auto& player = game->LocalPlayer();
    pruneSelection();
    std::set<std::string> types;
    if (!combat) {
        for (const auto& [id, object] : m_selectedList)
            if (isOwnedUnit(object, player))
                types.insert(object->getObjectName());
        if (types.empty())
            return;
    }

    ObjectMap matching;
    const auto view = visibleTiles();
    for (auto group = game->getObjectsBegin(); group != game->getObjectsEnd(); ++group) {
        if (!(group->first & OBJECT_UNIT))
            continue;
        for (const auto& [id, unit] : group->second) {
            if (!isOwnedUnit(unit, player))
                continue;
            const auto tile = unit->getPosition();
            if (!wholeMap && (tile.x < view.x || tile.x >= view.x + view.w ||
                              tile.y < view.y || tile.y >= view.y + view.h))
                continue;
            if (combat ? unit->hasWeapons() : types.contains(unit->getObjectName()))
                matching.emplace(id, unit);
        }
    }
    replaceSelection(std::move(matching));
}

void MapWidget::useControlGroup(std::size_t index, KeyModifiers modifiers)
{
    auto* game = GameMan::Instance();
    const auto& player = game->LocalPlayer();
    auto& group = m_controlGroups[index];
    pruneSelection();
    if (modifiers & (KeyModCtrl | SDL_KMOD_ALT)) {
        if (modifiers & KeyModCtrl)
            group.clear();
        for (const auto& [id, object] : m_selectedList)
            if (isOwnedUnit(object, player))
                group.insert(id);
        return;
    }

    ObjectMap recalled;
    int sumX = 0, sumY = 0;
    std::erase_if(group, [&](uint32_t id) {
        auto object = game->getObject(id);
        if (!isOwnedUnit(object, player))
            return true;
        sumX += object->getPosition().x;
        sumY += object->getPosition().y;
        recalled.emplace(id, std::move(object));
        return false;
    });
    if (recalled.empty())
        return;

    if (recalled == m_selectedList) {
        const int count = static_cast<int>(recalled.size());
        centerMapOn(SPoint(sumX / count, sumY / count));
    }
    if (modifiers & KeyModShift)
        for (const auto& [id, object] : m_selectedList)
            if (isOwnedUnit(object, player))
                recalled.emplace(id, object);
    replaceSelection(std::move(recalled));
}

void MapWidget::resetScenario(SPoint pos)
{
    BattleObserver::reset();
    m_overlay = Overlay::None;
    clearSelection();
    for (auto& group : m_controlGroups)
        group.clear();
    cancelInput();
    setMapPosition(pos);
    setEnabled(true);
}

void MapWidget::pruneSelection()
{
    GameMan* game = GameMan::Instance();
    auto* map = game->GetMap();
    for (auto entry = m_selectedList.begin(); entry != m_selectedList.end();)
    {
        const auto& object = entry->second;
        if (object->getStatus(STATUS_DESTROYED) || !game->getObject(entry->first) ||
            (map && object->getOwner() != game->LocalPlayer() &&
             !isExplored(*map, object->getPosition(), game->LocalPlayer())))
        {
            object->clearStatus(STATUS_SELECTED);
            entry = m_selectedList.erase(entry);
        }
        else
            ++entry;
    }
}

std::shared_ptr<BuilderClass> MapWidget::getSelectedBuilder()
{
    pruneSelection();
    if (m_selectedList.size() != 1)
        return {};

    const auto& object = m_selectedList.begin()->second;
    if ((object->getOwner() == GameMan::Instance()->LocalPlayer()) && object->hasAttribute(OBJECT_BUILDER))
        return std::static_pointer_cast<BuilderClass>(object);
    return {};
}

bool MapWidget::hasSelection()
{
    pruneSelection();
    return !m_selectedList.empty();
}

void MapWidget::selectLocalStructure(uint32_t id)
{
    auto& game = *GameMan::Instance();
    const auto object = game.getObject(id);
    if (object && object->hasAttribute(OBJECT_STRUCTURE) && object->getOwner() == game.LocalPlayer() &&
        !object->getStatus(STATUS_DESTROYED))
        replaceSelection({{id, object}});
}

void MapWidget::setOrdersEnabled(bool enabled, bool preserveMode)
{
    m_ordersEnabled = enabled;
    if (!enabled) {
        if (auto unit = m_pilot.lock(); preserveMode && unit) {
            releaseKeyboard();
            m_trigger = false;
            m_dragX.reset();
            unit->pilotInput(m_pilotHeading, 0, false);
        } else {
            leaveCockpit();
        }
        if (!preserveMode)
            cancelBuildingPlacement();
        else if (m_buildingPlacement)
            m_buildingPlacement->stroke.reset();
    }
}

void MapWidget::beginBuildingPlacement(uint32_t builderId, std::size_t option)
{
    const auto yard = std::dynamic_pointer_cast<BuilderClass>(GameMan::Instance()->getObject(builderId));
    if (yard && option < yard->constructionOptions().size())
        m_buildingPlacement = Placement{builderId, option, yard->constructionOptions()[option].structure == "Road", {}};
}

void MapWidget::paintRoadTo(SPoint tile)
{
    auto* game = GameMan::Instance();
    auto* map = game->GetMap();
    auto& placement = *m_buildingPlacement;
    const auto yard = std::dynamic_pointer_cast<BuilderClass>(game->getObject(placement.builder));
    if (!yard || !yard->canBuild(placement.option) || !map) {
        m_buildingPlacement.reset();
        return;
    }
    SPoint current = placement.stroke.value_or(tile);
    // Connect diagonal mouse movement with orthogonal steps so traffic can use it.
    const auto layTile = [&] {
        if (map->cellExists(current) && map->getCell(current)->isExplored(game->LocalPlayer().getPlayerNumber()))
            submit({OrderKind::Build, placement.builder, current.x, current.y, static_cast<uint32_t>(placement.option)});
    };
    layTile();
    while (current != tile) {
        if (std::abs(tile.x-current.x) >= std::abs(tile.y-current.y))
            current.x += tile.x > current.x ? 1 : -1;
        else
            current.y += tile.y > current.y ? 1 : -1;
        layTile();
    }
    placement.stroke = tile;
}

bool MapWidget::handleButtonDown(uint8_t button, SPoint p)
{
    if (!contains(p))
        return false;

    if (!m_pilot.expired()) {
        if (m_ordersEnabled && button == SDL_BUTTON_LEFT)
            m_dragX = p.x;
        return true;
    }
    if (button == SDL_BUTTON_MIDDLE && !m_mouseButtonDown && !(isLayingRoad() && m_buildingPlacement->stroke)) {
        m_panAnchor = p;
        m_edgeScroll = {};
        return true;
    }
    if (m_panAnchor) return true;
    const SPoint worldPosition = p - getPosition() + m_view * BLOCKSIZE;
    if (button == SDL_BUTTON_RIGHT)
        return issueUnitOrder(worldPosition);
    if (button != SDL_BUTTON_LEFT)
        return false;
    if (!m_ordersEnabled && isPlacingBuilding())
        return true;

    GameMan* game = GameMan::Instance();
    MapClass* map = game->GetMap();
    const SPoint tile = worldPosition / BLOCKSIZE;
    if (!map || !map->cellExists(tile))
        return false;

    if (isLayingRoad()) {
        paintRoadTo(tile);
        return true;
    }
    if (m_buildingPlacement) {
        const auto builder = std::dynamic_pointer_cast<BuilderClass>(game->getObject(m_buildingPlacement->builder));
        if (!builder || !builder->canBuild(m_buildingPlacement->option) ||
            submit({OrderKind::Build, builder->getObjectID(), tile.x, tile.y, static_cast<uint32_t>(m_buildingPlacement->option)}))
            m_buildingPlacement.reset();
        return true;
    }

    pruneSelection();
    const bool extend = m_modPressed & KeyModShift;
    m_mouseButtonDown = true;
    m_edgeScroll = SPoint(0, 0);
    m_scrollRemainder = 0;
    Application::Instance()->SetCursor(CURSOR_NORMAL);
    m_selectStart = m_selectEnd = p;
    if (!extend)
        clearSelection();

    const auto& player = game->LocalPlayer();
    const auto target = isExplored(*map, tile, player) ? map->getCell(tile)->getObject() : ObjectPtr{};
    if (target && !target->getStatus(STATUS_DESTROYED) && isExplored(*map, target->getPosition(), player))
    {
        const uint32_t id = target->getObjectID();
        if (extend && m_selectedList.erase(id))
            target->clearStatus(STATUS_SELECTED);
        else if (m_selectedList.empty() ||
                 (target->getOwner() == game->LocalPlayer() &&
                  m_selectedList.begin()->second->getOwner() == game->LocalPlayer()))
        {
            m_selectedList.emplace(id, target);
            target->setStatus(STATUS_SELECTED);
        }
    }
    return true;
}

void MapWidget::moveInFormation(std::vector<UnitClass*>& units, SPoint destination, bool inPlace)
{
    auto* map = GameMan::Instance()->GetMap();
    std::vector<FormationPlanner::Member> members;
    for (UnitClass* unit : units) {
        const bool infantry = unit->hasAttribute(OBJECT_INFANTRY);
        const auto kind = FormationPlanner::unitKind(unit->getObjectName(), infantry);
        if (unit->hasAttribute(OBJECT_AIRUNIT) || !FormationPlanner::joinsFormations(kind)) {
            if (!inPlace)
                submit({OrderKind::Move, unit->getObjectID(), destination.x * BLOCKSIZE + BLOCKSIZE / 2, destination.y * BLOCKSIZE + BLOCKSIZE / 2});
            continue;
        }
        const auto tile = unit->getPosition();
        const uint32_t id = unit->getObjectID();
        members.push_back({id, kind, {tile.x, tile.y}, FormationPlanner::roleOf(kind), unit->getSpeed(), infantry});
    }
    if (members.empty() || (inPlace && members.size() < 2))
        return;
    const auto canStand = [&](const auto& member, const FormationPlanner::Coord& point) {
        const SPoint tile(point.x, point.y);
        auto* cell = map->getCell(tile);
        if (cell->isMountain())
            return false;
        const auto occupant = cell->getGroundObject();
        return !occupant || occupant->getObjectID() == member.objectID;
    };
    // Doon Lunacy reserves one ground occupant per tile, including infantry.
    const auto plan = inPlace
        ? FormationPlanner::planInPlace(std::move(members), {0, -1}, map->w, map->h, canStand, 1, m_formation)
        : FormationPlanner::plan(std::move(members), {destination.x, destination.y}, map->w, map->h, canStand, 1, m_formation);
    for (const auto& [id, tile] : plan.slots)
        submit({OrderKind::Formation, id, tile.x, tile.y, std::bit_cast<uint32_t>(plan.groupSpeed)});
}

void MapWidget::cycleFormation()
{
    m_formation = FormationPlanner::shapeAt((FormationPlanner::positionOf(m_formation) + 1) % FormationPlanner::kShapeCount);
    if (!enabled() || !m_ordersEnabled)
        return;
    pruneSelection();
    std::vector<UnitClass*> units;
    for (const auto& [id, unit] : m_selectedList)
        if ((unit->getOwner() == GameMan::Instance()->LocalPlayer()) && unit->hasAttribute(OBJECT_UNIT))
            units.push_back(static_cast<UnitClass*>(unit.get()));
    moveInFormation(units, {}, true);
}

bool MapWidget::issueUnitOrder(SPoint worldPosition)
{
    if (!m_pilot.expired())
        return true;
    if (isPlacingBuilding()) {
        if (m_ordersEnabled)
            cancelBuildingPlacement();
        return true;
    }

    auto* game = GameMan::Instance();
    auto* map = game->GetMap();
    const SPoint tile = worldPosition / BLOCKSIZE;
    if (!map || !map->cellExists(tile))
        return false;
    if (!enabled() || !m_ordersEnabled)
        return true;

    pruneSelection();
    const auto& player = game->LocalPlayer();
    if (!sendOrder && game->isCityGame()) {
        const auto factory = getSelectedBuilder();
        if (factory && factory->setRallyPoint(player, tile))
            return true;
    }
    auto* cell = map->getCell(tile);
    const auto target = cell->getObject();
    const bool forceAttack = m_modPressed & KeyModCtrl;
    const bool visibleEnemy = target &&
        target->getOwner().getTeam() != player.getTeam() &&
        cell->isExplored(player.getPlayerNumber()) && isExplored(*map, target->getPosition(), player);

    std::vector<UnitClass*> movers;
    for (const auto& entry : m_selectedList)
    {
        const auto& selected = entry.second;
        if (selected->getOwner() != player || !selected->hasAttribute(OBJECT_UNIT))
            continue;

        auto& unit = static_cast<UnitClass&>(*selected);
        if (forceAttack)
            submit({OrderKind::ForceAttack, unit.getObjectID(), worldPosition.x, worldPosition.y});
        else if (visibleEnemy)
            submit({OrderKind::Attack, unit.getObjectID(), 0, 0, target->getObjectID()});
        else
            movers.push_back(&unit);
    }

    if (movers.size() == 1)
        submit({OrderKind::Move, movers.front()->getObjectID(), worldPosition.x, worldPosition.y});
    else if (!movers.empty() && game->isCityGame())
        moveInFormation(movers, tile, false);
    else if (!movers.empty())
        moveUnitGroup(*map, tile, std::move(movers));
    return true;
}

bool MapWidget::handleButtonUp(uint8_t button, SPoint p, uint8_t clicks)
{
    if (!m_pilot.expired()) {
        const bool wasDragging = button == SDL_BUTTON_LEFT && m_dragX.has_value();
        if (button == SDL_BUTTON_LEFT) m_dragX.reset();
        return wasDragging || contains(p);
    }
    if (button == SDL_BUTTON_MIDDLE && m_panAnchor) {
        m_panAnchor.reset();
        return true;
    }
    if (button == SDL_BUTTON_LEFT && isLayingRoad() && m_buildingPlacement->stroke) {
        m_buildingPlacement->stroke.reset();
        return true;
    }
    if (button != SDL_BUTTON_LEFT || !m_mouseButtonDown)
        return false;

    m_mouseButtonDown = false;
    if (clicks >= 2 && std::abs(p.x - m_selectStart.x) <= 4 && std::abs(p.y - m_selectStart.y) <= 4) {
        if (enabled() && m_selectedList.size() == 1)
            selectMatchingUnits(false, m_modPressed & KeyModCtrl);
        return true;
    }
    if (p == m_selectStart)
        return true;

    GameMan* game = GameMan::Instance();
    MapClass* map = game->GetMap();
    if (!map)
        return true;

    pruneSelection();
    if (!m_selectedList.empty() && m_selectedList.begin()->second->getOwner() != game->LocalPlayer())
        clearSelection();

    const SPoint origin = getPosition();
    const SPoint end(std::max<int>(x, std::min<int>(p.x, x + w - 1)),
                     std::max<int>(y, std::min<int>(p.y, y + h - 1)));
    const SPoint startTile = m_view + (m_selectStart - origin) / BLOCKSIZE;
    const SPoint endTile = m_view + (end - origin) / BLOCKSIZE;
    for (int tileX = std::min(startTile.x, endTile.x); tileX <= std::max(startTile.x, endTile.x); ++tileX)
    {
        for (int tileY = std::min(startTile.y, endTile.y); tileY <= std::max(startTile.y, endTile.y); ++tileY)
        {
            if (!map->cellExists(tileX, tileY))
                continue;
            ObjectPtr unit = map->getCell(SPoint(tileX, tileY))->getObject();
            if (unit && unit->hasAttribute(OBJECT_UNIT) &&
                (unit->getOwner() == GameMan::Instance()->LocalPlayer()) && !unit->getStatus(STATUS_DESTROYED) &&
                m_selectedList.emplace(unit->getObjectID(), unit).second)
                unit->setStatus(STATUS_SELECTED);
        }
    }
    return true;
}

Rect MapWidget::visibleTiles() const
{
    const auto* map = GameMan::Instance()->GetMap();
    if (!map)
        return {};

    const int columns = std::min<int>(map->w, (w + BLOCKSIZE - 1) / BLOCKSIZE);
    const int rows = std::min<int>(map->h, (h + BLOCKSIZE - 1) / BLOCKSIZE);
    return Rect(m_view, UPoint(columns, rows));
}

bool MapWidget::canToggleCockpit()
{
    if (!m_allowPilot || !enabled() || !m_ordersEnabled || m_selectedList.size() != 1)
        return false;
    const auto unit = std::dynamic_pointer_cast<UnitClass>(m_selectedList.begin()->second);
    return unit && unit->canPilot();
}

bool MapWidget::toggleCockpit()
{
    if (inCockpit()) {
        leaveCockpit();
        return true;
    }
    if (!canToggleCockpit())
        return false;
    const auto unit = std::static_pointer_cast<UnitClass>(m_selectedList.begin()->second);
    cancelInput();
    unit->beginPilot();
    m_pilot = unit;
    m_pilotHeading = -unit->facingOctant() * float(M_PI / 4);
    centerMapOn(unit->getPosition());
    return true;
}

void MapWidget::leaveCockpit()
{
    if (auto unit = m_pilot.lock()) {
        // A restart may already have replaced the map and its owners.
        if (GameMan::Instance()->getObject(unit->getObjectID()) == unit)
            unit->endPilot();
        m_pilot.reset();
    }
    m_trigger = false;
    m_dragX.reset();
    releaseKeyboard();
}

void MapWidget::updateCamera(float dt)
{
    const auto* map = GameMan::Instance()->GetMap();
    if (!map)
        return;

    if (auto unit = m_pilot.lock()) {
        if (!unit->canPilot()) {
            leaveCockpit();
            return;
        }
        if (!m_ordersEnabled)
            return;
        if (BattleObserver::ownsInput()) {
            centerMapOn(unit->getPosition());
            return;
        }
        const int steer = bool(m_scrollKeys & ScrollRight) - bool(m_scrollKeys & ScrollLeft);
        m_pilotHeading = std::remainder(m_pilotHeading + steer * std::min(dt,.1f) * 2.4f, 2.f * float(M_PI));
        const int throttle = bool(m_scrollKeys & ScrollUp) - bool(m_scrollKeys & ScrollDown);
        unit->pilotInput(m_pilotHeading, throttle, m_trigger);
        centerMapOn(unit->getPosition());
        return;
    }
    SPoint direction;
    if (!m_mouseButtonDown && !m_panAnchor) {
        direction.x = std::clamp(m_edgeScroll.x + bool(m_scrollKeys & ScrollRight) -
                                 bool(m_scrollKeys & ScrollLeft), -1, 1);
        direction.y = std::clamp(m_edgeScroll.y + bool(m_scrollKeys & ScrollDown) -
                                 bool(m_scrollKeys & ScrollUp), -1, 1);
    }

    constexpr float tilesPerSecond = 25.0f;
    m_scrollRemainder = direction.x || direction.y ? m_scrollRemainder + dt * tilesPerSecond : 0;
    const int steps = static_cast<int>(m_scrollRemainder);
    m_scrollRemainder -= steps;

    const auto view = visibleTiles();
    m_view.x = std::clamp(view.x + direction.x * steps, 0, map->w - view.w);
    m_view.y = std::clamp(view.y + direction.y * steps, 0, map->h - view.h);
}

void MapWidget::centerMapOn(SPoint tile)
{
    const auto* map = GameMan::Instance()->GetMap();
    if (!map)
        return;

    const auto view = visibleTiles();
    m_edgeScroll = SPoint(0, 0);
    m_scrollRemainder = 0;
    Application::Instance()->SetCursor(CURSOR_NORMAL);
    m_view.x = std::clamp(tile.x - view.w / 2, 0, map->w - view.w);
    m_view.y = std::clamp(tile.y - view.h / 2, 0, map->h - view.h);
}

bool MapWidget::applyExternalView(int x, int y, const std::vector<uint32_t>& ids)
{
    if (inCockpit()) return false;
    auto& game = *GameMan::Instance();
    const auto* map = game.GetMap();
    if (!map || x < 0 || y < 0 || x >= map->w || y >= map->h || ids.size() > 64)
        return false;
    ObjectMap selection;
    for (const auto id : ids) {
        const auto object = game.getObject(id);
        if (!object || object->getOwner() != game.LocalPlayer() ||
            !object->getStatus(STATUS_ACTIVE) ||
            object->getStatus(STATUS_DESTROYED | STATUS_PICKEDUP) ||
            !object->hasAttribute(OBJECT_UNIT | OBJECT_STRUCTURE))
            continue;
        selection.emplace(id, object);
    }
    centerMapOn(SPoint(x, y));
    replaceSelection(std::move(selection));
    return true;
}

bool MapWidget::enterExternalCockpit(uint32_t id)
{
    if (inCockpit() || !m_allowPilot || !enabled() || !m_ordersEnabled) return false;
    const auto unit = std::dynamic_pointer_cast<UnitClass>(GameMan::Instance()->getObject(id));
    if (!unit || !unit->canPilot()) return false;
    replaceSelection({{id, unit}});
    return toggleCockpit();
}

bool MapWidget::leaveExternalCockpit()
{
    if (!inCockpit()) return false;
    leaveCockpit();
    return true;
}

void MapWidget::applyExternalPilot(float heading, int throttle, bool trigger)
{
    if (auto unit = m_pilot.lock(); unit && unit->canPilot() && m_ordersEnabled) {
        m_pilotHeading = std::remainder(heading, 2.f * float(M_PI));
        unit->pilotInput(m_pilotHeading, std::clamp(throttle, -1, 1), trigger);
    }
}

void MapWidget::neutralExternalPilot()
{
    m_trigger = false;
    m_dragX.reset();
    releaseKeyboard();
    if (auto unit = m_pilot.lock(); unit && unit->canPilot())
        unit->pilotInput(m_pilotHeading, 0, false);
}

const char* MapWidget::cityOverlayName() const
{
    static constexpr const char* labels[] = {"Map", "Power", "Traffic", "Pollution", "Land value", "Crime", "Population", "Windtraps"};
    return labels[static_cast<int>(m_overlay)];
}

const char* MapWidget::cycleCityOverlay()
{
    m_overlay = static_cast<Overlay>((static_cast<int>(m_overlay) + 1) % static_cast<int>(Overlay::Count));
    return cityOverlayName();
}

void MapWidget::drawCityOverlay(Image& dest, SPoint origin, const Rect& view)
{
    if (m_overlay == Overlay::None)
        return;
    auto* game = GameMan::Instance();
    const auto& districts = game->districts();
    const auto owner = game->LocalPlayer().getPlayerNumber();
    if (m_overlay == Overlay::Windtraps) {
        constexpr int radius = 12;
        for (auto group = game->getObjectsBegin(); group != game->getObjectsEnd(); ++group) {
            if (!(group->first & OBJECT_STRUCTURE))
                continue;
            for (const auto& [id, object] : group->second) {
                const auto center = object->getPosition();
                if (object->getObjectName() != "Windtrap" || object->getStatus(STATUS_DESTROYED) ||
                    !game->GetMap()->getCell(center)->isExplored(owner))
                    continue;
                for (int row = std::max(0, center.y-m_view.y-radius); row < view.h && row <= center.y-m_view.y+radius; ++row)
                    for (int col = std::max(0, center.x-m_view.x-radius); col < view.w && col <= center.x-m_view.x+radius; ++col) {
                        const SPoint tile = m_view + SPoint(col, row);
                        const int distance = tileDistanceSquared(tile, center);
                        if (distance <= radius*radius && game->GetMap()->getCell(tile)->isExplored(owner)) {
                            Rect border(origin + SPoint(col,row)*BLOCKSIZE, UPoint(BLOCKSIZE,BLOCKSIZE));
                            dest.drawRect(border, distance >= (radius-1)*(radius-1) ? COLOUR_YELLOW : COLOUR_LIGHTBLUE);
                        }
                    }
            }
        }
        return;
    }
    for (int row = 0; row < view.h; ++row)
        for (int col = 0; col < view.w; ++col) {
            auto* cell = game->GetMap()->getCell(m_view + SPoint(col,row));
            if (!cell->isExplored(owner))
                continue;
            int value = 0;
            if (m_overlay == Overlay::Traffic) {
                if (cell->roadOwner() < 0)
                    continue;
                value = cell->roadTraffic;
            } else {
                const auto object = cell->getGroundObject();
                if (!object || object->getStatus(STATUS_DESTROYED))
                    continue;
                const auto it = districts.find(object->getObjectID());
                if (it == districts.end())
                    continue;
                const auto& sample = it->second;
                switch (m_overlay) {
                    case Overlay::Power: value = sample.powered * 250; break;
                    case Overlay::Pollution: value = sample.pollution; break;
                    case Overlay::Land: value = sample.land; break;
                    case Overlay::Crime: value = sample.crime; break;
                    case Overlay::Population: value = sample.density; break;
                    default: break;
                }
            }
            const int color = value == 0 ? COLOUR_DARKGREY : value < 64 ? COLOUR_LIGHTBLUE :
                              value < 128 ? COLOUR_YELLOW : value < 192 ? COLOUR_ORANGE : COLOUR_RED;
            Rect border(origin + SPoint(col,row) * BLOCKSIZE, UPoint(BLOCKSIZE,BLOCKSIZE));
            dest.drawRect(border, color);
        }
}

void MapWidget::drawPlacementFootprint(Image& dest, SPoint origin)
{
    if (!m_ordersEnabled || !m_buildingPlacement || !m_pointer || sendOrder)
        return;
    const auto& placement = *m_buildingPlacement;
    auto* game = GameMan::Instance();
    const auto builder = std::dynamic_pointer_cast<BuilderClass>(game->getObject(placement.builder));
    if (!builder || placement.option >= builder->constructionOptions().size())
        return;
    const auto tile = m_view + (*m_pointer - getPosition()) / BLOCKSIZE;
    if (!isExplored(*game->GetMap(), tile, game->LocalPlayer()))
        return;
    const auto& plan = builder->constructionOptions()[placement.option];
    const Rect footprint(origin + (tile - m_view) * BLOCKSIZE, plan.footprint * BLOCKSIZE);
    auto outline = footprint.intersectRect(Rect(origin, getSize()));
    if (outline.w > 1 && outline.h > 1)
        dest.drawRect(outline, builder->canPlaceBuilding(tile, placement.option) ? COLOUR_LIGHTGREEN : COLOUR_RED);
}

void MapWidget::draw(Image& dest, SPoint off)
{
    GameMan* gman = GameMan::Instance();
    MapClass* m_map = gman->GetMap();
    if (!m_map)
        return;

    if (auto unit = m_pilot.lock(); unit && unit->canPilot()) {
        const auto center = visibleTiles();
        BattleObserver::present(*gman, center.x + center.w/2, center.y + center.h/2,
                                m_selectedList, unit->getObjectID(), m_pilotHeading);
        drawCockpit(dest, Rect(off + getPosition(), getSize()), *unit, m_pilotHeading, !m_ordersEnabled);
        return;
    }
    pruneSelection();
    const auto& player = gman->LocalPlayer();
    const auto view = visibleTiles();
    const int columns = view.w;
    const int rows = view.h;

    BattleObserver::present(*gman, view.x + columns/2, view.y + rows/2, m_selectedList);
    LiveGraphics::beginView();
    for (int i = 0; i < columns; ++i)
        for (int j = 0; j < rows; ++j)
            m_map->getCell(SPoint(i + m_view.x, j + m_view.y))
                ->draw(dest, SPoint(off.x + x + BLOCKSIZE * i, off.y + y + BLOCKSIZE * j));

    const auto drawObject = [&](const ObjectPtr& object) {
        if (!isExplored(*m_map, object->getPosition(), player))
            return;
        // Selecting a unit can play a voice. Set the render flag directly
        // so drawing a second viewport never issues a selection event.
        const bool wasSelected = object->getStatus(STATUS_SELECTED);
        if (m_selectedList.contains(object->getObjectID()))
            object->ObjectClass::setStatus(STATUS_SELECTED);
        else
            object->clearStatus(STATUS_SELECTED);
        object->draw(dest, off + getPosition(), m_view);
        if (wasSelected)
            object->ObjectClass::setStatus(STATUS_SELECTED);
        else
            object->clearStatus(STATUS_SELECTED);
    };
    std::stack<const ObjectMap*> attributeKeys;
    for(ObjectTypeMap::const_iterator objTypeMap = GameMan::Instance()->getObjectsBegin(); objTypeMap != GameMan::Instance()->getObjectsEnd(); objTypeMap++) {
	uint32_t attribute = objTypeMap->first;
	if(attribute & OBJECT_WEAPON || attribute & OBJECT_AIRUNIT) {
	    attributeKeys.push(&objTypeMap->second);
	    continue;
	}
	for(ObjectMap::const_iterator objMap = (*objTypeMap).second.begin(); objMap != (*objTypeMap).second.end(); objMap++) {
            drawObject(objMap->second);
	}
    }
    while(!attributeKeys.empty()) {
	for(ObjectMap::const_iterator objMap = attributeKeys.top()->begin(); objMap != attributeKeys.top()->end(); objMap++) {
            drawObject(objMap->second);
	}
	attributeKeys.pop();
    }

    LiveGraphics::endView();
    drawCityOverlay(dest, off + getPosition(), view);
    for (ObjectMap::const_iterator iter = m_selectedList.begin(); iter != m_selectedList.end(); iter++)
        if ((*iter).second->isOnScreen(Rect(m_view.x*BLOCKSIZE, m_view.y*BLOCKSIZE, w, h)))
	    (*iter).second->drawSelectionBox(dest);

    if (m_selectedList.size() == 1) {
        const auto* factory = dynamic_cast<const BuilderClass*>(m_selectedList.begin()->second.get());
        if (factory && factory->getOwner() == player && factory->rallyPoint()) {
            const SPoint tile = *factory->rallyPoint() - m_view;
            if (tile.x >= 0 && tile.y >= 0 && tile.x < columns && tile.y < rows) {
                const SPoint center = off + getPosition() + tile * BLOCKSIZE + BLOCKSIZE / 2;
                Rect marker(center - SPoint(3, 3), UPoint(7, 7));
                if (center.x + 3 < off.x + x + w && center.y + 3 < off.y + y + h)
                    dest.drawRect(marker, COLOUR_YELLOW);
            }
        }
    }
    drawPlacementFootprint(dest, off + getPosition());

    if (m_mouseButtonDown && m_selectEnd != m_selectStart)
    {
        if (m_selectStart.x < m_selectEnd.x)
        {
            m_selectRect.x = m_selectStart.x;
            m_selectRect.w = m_selectEnd.x - m_selectStart.x;
        }
        else
        {
            m_selectRect.x = m_selectEnd.x;
            m_selectRect.w = m_selectStart.x - m_selectEnd.x;
        }
        
        if (m_selectStart.y < m_selectEnd.y)
        {
            m_selectRect.y = m_selectStart.y;
            m_selectRect.h = m_selectEnd.y - m_selectStart.y;
        }
        else
        {
            m_selectRect.y = m_selectEnd.y;
            m_selectRect.h = m_selectStart.y - m_selectEnd.y;
        }
        
        dest.drawRect(m_selectRect, 255);
    }

}
