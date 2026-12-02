#include <algorithm>

#include "GameMan.h"
#include "PythonObjects.h"
#include <string_view>
#include "objects/BuilderClass.h"
#include "objects/AirUnit.h"
#include "objects/RefineryClass.h"

namespace {
const UnitProduction infantry{"Infantry", 100, 3};
const UnitProduction troopers{"Troopers", 200, 5};
const UnitProduction tank{"Tank", 300, 8};
const UnitProduction quad{"Quad", 200, 5};

const UnitProduction* productionFor(const std::string& structure)
{
    if (structure == "Barracks")
        return &infantry;
    if (structure == "Light Fctry")
        return &quad;
    if (GameMan::Instance()->getCampaignMission() > 0 || GameMan::Instance()->isCityGame()) {
        if (structure == "WOR")
            return &troopers;
        if (structure == "Heavy Fctry")
            return &tank;
    }
    return nullptr;
}
}

BuilderClass::BuilderClass(const PlayerClass& newOwner, const std::string& structureName, uint32_t attribute)
    : StructureClass(newOwner, structureName, attribute | OBJECT_BUILDER)
{
    const int mission = GameMan::Instance()->getCampaignMission();
    const bool city = GameMan::Instance()->isCityGame();
    if (city) {
        const auto plans = python::list(python::import("city_buildings").attr("factory_plans")(
            structureName, newOwner.getHouse(), GameMan::Instance()->cityTechLevel()));
        for (const auto& row : getPyObjectVector<python::object>(plans))
            m_units.push_back({python::extract<std::string>(row[0]), python::extract<int>(row[1]),
                               python::extract<float>(row[2]), python::extract<std::string>(row[3])});
        if (structureName == "Airport" && std::any_of(m_units.begin(), m_units.end(),
                [](const auto& plan) { return plan.unit == "City Airplane"; })) {
            const auto definition = DataCache::Instance()->getPyObject("objects", structureName);
            if (PyObject_HasAttrString(definition.ptr(), "free_plane_seconds")) {
                m_freePlaneInterval = python::extract<float>(definition.attr("free_plane_seconds"));
                m_freePlaneWait = m_freePlaneInterval;
            }
        }
    } else if (const auto* recipe = productionFor(structureName))
        m_units.push_back(*recipe);
    if ((!mission && !city) || structureName != "Const Yard" || (!city && newOwner.getHouse() > HOUSE_HARKONNEN))
        return;
    const python::object catalog = city ? python::import("city_buildings").attr("construction")
                                        : python::import("structures").attr("campaign_construction");
    for (const auto& row : getPyObjectVector<python::object>(catalog)) {
        if (!city) {
            const std::string houses = python::extract<std::string>(row[3]);
            if (mission < python::extract<int>(row[2])() || houses.find("AOH"[newOwner.getHouse()]) == houses.npos)
                continue;
        }
        const std::string name = python::extract<std::string>(row[0]);
        if (city && name == "Road") {
            m_options.push_back({name, python::extract<int>(row[1]), SPoint(1,1)});
            continue;
        }
        const auto definition = DataCache::Instance()->getPyObject("objects", name);
        const bool hasConstructionSize = city && PyObject_HasAttrString(definition.ptr(), "construction_size");
        const auto size = definition.attr(hasConstructionSize ? "construction_size" : "size");
        m_options.push_back({name, python::extract<int>(row[1]), python::extract<SPoint>(size), hasConstructionSize});
    }
}

bool BuilderClass::hasPrerequisite(const UnitProduction& recipe) const
{
    if (recipe.prerequisite.empty())
        return true;
    auto* game = GameMan::Instance();
    for (auto group = game->getObjectsBegin(); group != game->getObjectsEnd(); ++group)
        if (group->first & OBJECT_STRUCTURE)
            for (const auto& [id, object] : group->second)
                if (object->getOwner() == getOwner() && !object->getStatus(STATUS_DESTROYED) &&
                    object->getObjectName() == recipe.prerequisite)
                    return true;
    return false;
}

const char* BuilderClass::airportOrderBlock() const
{
    auto& game = *GameMan::Instance();
    if (getObjectName() != "Airport" || !game.isCityGame())
        return nullptr;
    if (!game.cityPlanePurchase())
        return "Plane purchases off";
    if (!game.cityHasPower(getOwner().getHouse()))
        return "Need power";
    int planes = 0;
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group) {
        for (const auto& [id, object] : group->second) {
            if (object->getOwner() != getOwner() || object->getStatus(STATUS_DESTROYED))
                continue;
            if (object->getObjectName() == "City Airplane")
                ++planes;
            else if (const auto* builder = dynamic_cast<const BuilderClass*>(object.get());
                     builder && builder->queuedUnit() && builder->queuedUnit()->unit == "City Airplane")
                ++planes;
        }
    }
    if (planes >= 10)
        return "Plane limit: 10";
    if (!game.cityPlaneBuildTime() && !getOwner().getMap()->getCell(airportRunway())->allowsUnit(true))
        return "Runway blocked";
    return nullptr;
}

bool BuilderClass::canProduceUnit(std::size_t option) const
{
    const auto* recipe = getUnitProduction(option);
    return recipe && !getStatus(STATUS_DESTROYED) &&
           (m_producing || (getOwner().getCredits() >= recipe->cost && hasPrerequisite(*recipe) && !airportOrderBlock()));
}

bool BuilderClass::queueUnit(PlayerClass& player, std::size_t option)
{
    if (player != getOwner() || m_producing || !canProduceUnit(option))
        return false;
    const auto& recipe = m_units[option];
    const int spiceBefore = player.getStoredSpice();
    if (!player.spendCredits(recipe.cost))
        return false;
    if (getObjectName() == "Airport" && recipe.unit == "City Airplane" && !GameMan::Instance()->cityPlaneBuildTime()) {
        if (launchCityAirplane())
            return true;
        player.refundCredits(recipe.cost, spiceBefore - player.getStoredSpice());
        return false;
    }
    m_reservedSpice = spiceBefore - player.getStoredSpice();
    m_queuedOption = option;
    m_trainingTime = recipe.seconds;
    m_producing = true;
    m_trainingHeld = false;
    return true;
}

bool BuilderClass::cancelUnitProduction(PlayerClass& player)
{
    const auto* recipe = queuedUnit();
    if (!recipe || player != getOwner() || getStatus(STATUS_DESTROYED))
        return false;
    player.refundCredits(recipe->cost, m_reservedSpice);
    m_producing = false;
    m_trainingHeld = false;
    m_trainingTime = 0;
    m_reservedSpice = 0;
    return true;
}

bool BuilderClass::canHoldTraining() const
{
    return m_producing && m_trainingTime > 0 && !getStatus(STATUS_DESTROYED) &&
           getObjectName() != "Airport" && GameMan::Instance()->isCityGame();
}

bool BuilderClass::setTrainingHeld(PlayerClass& player, bool held)
{
    if (player != getOwner() || !canHoldTraining())
        return false;
    m_trainingHeld = held;
    return true;
}

int BuilderClass::productionPercent() const
{
    const auto* recipe = queuedUnit();
    if (!recipe)
        return 0;
    if (recipe->seconds <= 0)
        return 100;
    return static_cast<int>(100.f * std::clamp(1.f - m_trainingTime / recipe->seconds, 0.f, 1.f));
}

bool BuilderClass::canBuild(std::size_t option) const
{
    return option < m_options.size() && !getStatus(STATUS_DESTROYED) &&
           getOwner().getCredits() >= m_options[option].cost;
}

bool BuilderClass::canPlaceBuilding(SPoint tile, std::size_t option) const
{
    const auto& player = getOwner();
    if (!canBuild(option) || !player.getMap())
        return false;

    auto* map = player.getMap();
    const auto& plan = m_options[option];
    const int width = plan.footprint.x, height = plan.footprint.y;
    const bool zone = GameMan::Instance()->isCityGame() && plan.structure.ends_with(" Zone");
    bool rock = false;
    for (int row = 0; row < height; ++row)
        for (int column = 0; column < width; ++column) {
            const auto position = tile + SPoint(column, row);
            if (!map->cellExists(position))
                return false;
            auto* cell = map->getCell(position);
            rock |= cell->isRock();
            if (cell->isMountain() || cell->hasAGroundObject() || cell->roadOwner() >= 0 ||
                (!cell->isRock() && !(zone && cell->isSand() && !cell->isBloom())))
                return false;
        }

    if (!rock)
        return false;

    // Allow expansion from any owned building, including a refinery built earlier.
    bool touchesBase = false;
    for (int row = tile.y - 2; row < tile.y + height + 2 && !touchesBase; ++row)
        for (int column = tile.x - 2; column < tile.x + width + 2 && !touchesBase; ++column) {
            const SPoint adjacent(column, row);
            if (map->cellExists(adjacent)) {
                const auto object = map->getCell(adjacent)->getGroundObject();
                touchesBase = (object && !object->getStatus(STATUS_DESTROYED) &&
                               object->hasAttribute(OBJECT_STRUCTURE) && object->getOwner() == player) ||
                              map->getCell(adjacent)->roadOwner() == player.getHouse();
            }
        }
    return touchesBase;
}

bool BuilderClass::placeBuilding(PlayerClass& player, SPoint tile, std::size_t option) const
{
    if (player != getOwner() || !canPlaceBuilding(tile, option))
        return false;

    const auto& plan = m_options[option];
    auto* map = player.getMap();
    if (plan.structure == "Road") {
        GameMan::Instance()->addCityRoad(tile, player.getHouse());
        player.spendCredits(plan.cost);
        map->viewMap(player.getTeam(), tile, 1);
        return true;
    }
    const auto structure = player.placeStructure(getObjectID(), getPosition(), plan.structure, tile,
        plan.hasConstructionSize ? std::optional(plan.footprint) : std::nullopt);
    if (!structure)
        return false;
    player.spendCredits(plan.cost);
    static_cast<StructureClass&>(*structure).setJustPlaced();
    if (auto* airport = dynamic_cast<BuilderClass*>(structure.get()); airport && airport->m_freePlaneInterval > 0)
        airport->m_freePlaneWait = 0;
    if (auto* refinery = dynamic_cast<RefineryClass*>(structure.get()))
        refinery->requestHarvester();
    return true;
}

SPoint BuilderClass::airportRunway() const
{
    const auto centre = getPosition() + getSize() / (2 * BLOCKSIZE);
    const auto runway = centre + SPoint(3, 0);
    return getOwner().getMap()->cellExists(runway) ? runway : centre;
}

bool BuilderClass::launchCityAirplane(bool freePlane)
{
    const auto runway = airportRunway();
    auto* map = getOwner().getMap();
    if (!map->getCell(runway)->allowsUnit(true))
        return false;
    auto plane = std::dynamic_pointer_cast<UnitClass>(getOwner().placeUnit("City Airplane", runway));
    if (!plane)
        return false;
    if (freePlane) {
        auto* aircraft = dynamic_cast<AirUnit*>(plane.get());
        if (!aircraft) {
            GameMan::Instance()->removeObject(plane->getObjectID());
            return false;
        }
        aircraft->markFreeCityPlane();
    }
    const bool westbound = runway.x > map->w - 20;
    plane->setAngle(westbound ? LEFT : RIGHT);
    plane->setDestination(SPoint(westbound ? 0 : map->w - 1, runway.y) * BLOCKSIZE + BLOCKSIZE / 2);
    return true;
}

void BuilderClass::updateFreeCityPlane(float dt)
{
    if (m_freePlaneInterval <= 0 || dt <= 0)
        return;
    m_freePlaneWait -= dt;
    if (m_freePlaneWait > 0)
        return;
    m_freePlaneWait = 5; // Retry at the city aircraft tick when power, capacity or runway is unavailable.
    auto& game = *GameMan::Instance();
    if (!game.cityHasPower(getOwner().getHouse()))
        return;
    std::vector<BuilderClass*> airports;
    int freePlanes = 0;
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group) {
        if (!(group->first & (OBJECT_AIRUNIT | OBJECT_BUILDER)))
            continue;
        for (const auto& [id, object] : group->second) {
            if (object->getOwner() != getOwner() || object->getStatus(STATUS_DESTROYED))
                continue;
            if (auto* airport = dynamic_cast<BuilderClass*>(object.get()); airport && airport->m_freePlaneInterval > 0)
                airports.push_back(airport);
            else if (const auto* plane = dynamic_cast<const AirUnit*>(object.get()); plane && plane->isFreeCityPlane())
                ++freePlanes;
        }
    }
    const bool perAirport = game.cityPlaneFreePerAirport();
    const int allowance = perAirport ? static_cast<int>(airports.size()) : 1;
    if (freePlanes >= allowance || !launchCityAirplane(true))
        return;
    if (perAirport)
        m_freePlaneWait = m_freePlaneInterval;
    else
        for (auto* airport : airports)
            airport->m_freePlaneWait = airport->m_freePlaneInterval;
}

bool BuilderClass::setRallyPoint(const PlayerClass& player, SPoint tile)
{
    if (player != getOwner() || !GameMan::Instance()->isCityGame() || m_units.empty() ||
        getObjectName() == "Airport" || getStatus(STATUS_DESTROYED) || !player.getMap()->cellExists(tile))
        return false;
    if (player.getMap()->getCell(tile)->getGroundObject().get() == this)
        m_rallyPoint.reset();
    else
        m_rallyPoint = tile;
    return true;
}

bool BuilderClass::deployTrainedUnit(const std::string& unit)
{
    const auto deployed = deployUnitNearby(unit.c_str(), m_rallyPoint);
    if (deployed && m_rallyPoint)
        deployed->setDestination(*m_rallyPoint * BLOCKSIZE + BLOCKSIZE / 2);
    return bool(deployed);
}

void BuilderClass::update(float dt)
{
    StructureClass::update(dt);
    if (getStatus(STATUS_DESTROYED))
        return;
    if (m_producing && !m_trainingHeld) {
        const auto& unit = m_units[m_queuedOption].unit;
        const bool airportPlane = unit == "City Airplane" && getObjectName() == "Airport";
        float progress = dt;
        if (GameMan::Instance()->isCityGame() && !airportPlane)
            progress *= healthFraction();
        m_trainingTime = std::max(0.0f, m_trainingTime - progress);
        if (m_trainingTime == 0) {
            const bool deployed = airportPlane ? launchCityAirplane() : deployTrainedUnit(unit);
            if (deployed)
                m_producing = false;
        }
    }
    updateFreeCityPlane(dt);
}

// vim:ts=8:sw=4:et
