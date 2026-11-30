#include "GameMan.h"
#include "Log.h"
#include "objects/BuilderClass.h"

#include <algorithm>
#include <cstdlib>

std::string GameMan::cityCaption(int page) const
{
    if (m_noticeUntil > m_elapsed)
        return "Shield Wall breached";
    return python::extract<std::string>(m_city.attr("caption")(static_cast<int>(m_localHouse), page));
}

SkirmishOutcome GameMan::cityMissionOutcome() const
{
    const auto outcome = getCampaignOutcome();
    // Timed city scenarios ask the player to keep a base until the clock runs out.
    if ((m_objective.finishFlags & 8) && m_objective.timeoutSeconds > 0 && m_elapsed >= m_objective.timeoutSeconds) {
        for (const auto& [type, objects] : m_objects)
            if (type & OBJECT_STRUCTURE)
                for (const auto& [id, object] : objects)
                    if (object->getOwner() == LocalPlayer() && !object->getStatus(STATUS_DESTROYED) &&
                        countsAsCampaignBase(object->getObjectName()))
                        return SkirmishOutcome::Victory;
        return SkirmishOutcome::Defeat;
    }
    if (outcome != SkirmishOutcome::Ongoing)
        return outcome;
    return python::extract<bool>(m_city.attr("won")) ? SkirmishOutcome::Victory : SkirmishOutcome::Ongoing;
}

void GameMan::changeCityTax(int delta)
{
    const int house = m_localHouse;
    const auto budget = m_city.attr("budgets")[house];
    m_city.attr("set_tax")(house, python::extract<int>(budget.attr("rate"))() + delta);
}

int GameMan::policeFunding() const
{
    return python::extract<int>(m_city.attr("budgets")[static_cast<int>(m_localHouse)].attr("police"));
}

void GameMan::changePoliceFunding(int delta)
{
    m_city.attr("set_police")(static_cast<int>(m_localHouse), policeFunding() + delta);
}

bool GameMan::deployCityMCV(const ObjectPtr& unit)
{
    if (!isCityGame() || !unit || unit->getObjectName() != "MCV" ||
        unit->getOwner() != LocalPlayer() || unit->getStatus(STATUS_DESTROYED | STATUS_MOVING))
        return false;
    const auto origin = unit->getPosition();
    const auto yard = DataCache::Instance()->getPyObject("objects", "Const Yard");
    const SPoint size = python::extract<SPoint>(yard.attr("size"));
    for (int y = 0; y < size.y; ++y)
        for (int x = 0; x < size.x; ++x) {
            const auto tile = origin + SPoint(x,y);
            if (!m_map->cellExists(tile))
                return false;
            auto* cell = m_map->getCell(tile);
            const auto occupant = cell->getGroundObject();
            if (!cell->isRock() || cell->isMountain() || (occupant && occupant != unit))
                return false;
        }
    if (!LocalPlayer().placeStructure(unit->getObjectID(), origin, "Const Yard", origin))
        return false;
    removeObject(unit->getObjectID());
    return true;
}

void GameMan::addCityRoad(SPoint tile, int house)
{
    auto* cell = m_map->getCell(tile);
    if (cell->roadOwner() < 0)
        m_cityRoads.push_back(tile);
    cell->setRoadOwner(house);
}

void GameMan::updateCityEvents()
{
    if (!m_breach || m_elapsed < m_breach->seconds)
        return;
    const auto event = *m_breach;
    m_breach.reset();
    for (int y = event.y; y < std::min(m_map->h, event.y+event.height); ++y)
        for (int x = event.x; x < std::min(m_map->w, event.x+event.width); ++x) {
            auto* cell = m_map->getCell(SPoint(x,y));
            if (cell->isMountain()) {
                cell->setType(Terrain_Sand);
                MapGenerator::Instance()->refreshTerrain(SPoint(x,y));
            }
        }
    if (!m_natives)
        m_natives = std::make_unique<PlayerClass>(HOUSE_FREMEN, HOUSE_FREMEN, HOUSE_FREMEN, 0, 3, true);
    const SPoint center(event.x + event.width/2, event.y + event.height/2);
    int spawned = 0;
    for (int radius = 0; radius <= std::max(event.width,event.height) && spawned < event.worms; ++radius)
        for (int dy = -radius; dy <= radius && spawned < event.worms; ++dy)
            for (int dx = -radius; dx <= radius && spawned < event.worms; ++dx) {
                if (std::max(std::abs(dx),std::abs(dy)) != radius)
                    continue;
                const auto tile = center + SPoint(dx,dy);
                if (m_map->cellExists(tile) && m_map->getCell(tile)->isSand() &&
                    m_natives->placeUnit("Sandworm",tile))
                    ++spawned;
            }
    LOG(LV_INFO, "City", "%s", m_breachText.c_str());
    m_noticeUntil = m_elapsed + 10;
}

void GameMan::updateCityOpponents()
{
    if (m_elapsed < m_nextCityAI)
        return;
    m_nextCityAI = m_elapsed + 15;
    ObjectPtr objective;
    for (const auto& [type, objects] : m_objects)
        if (type & OBJECT_STRUCTURE)
            for (const auto& [id, object] : objects)
                if (object->getOwner() == LocalPlayer() && !object->getStatus(STATUS_DESTROYED) &&
                    (!objective || object->getObjectName() == "Const Yard"))
                    objective = object;

    for (auto& player : m_players) {
        if (!player.isAI())
            continue;
        python::dict counts;
        std::vector<std::shared_ptr<BuilderClass>> builders;
        std::vector<std::shared_ptr<UnitClass>> army;
        for (const auto& [type, objects] : m_objects)
            for (const auto& [id, object] : objects) {
                if (object->getOwner() != player || object->getStatus(STATUS_DESTROYED))
                    continue;
                const auto& name = object->getObjectName();
                counts[name] = python::extract<int>(counts.get(name,0))() + 1;
                if (type & OBJECT_BUILDER)
                    builders.push_back(std::static_pointer_cast<BuilderClass>(object));
                else if ((type & OBJECT_UNIT) && object->hasWeapons())
                    army.push_back(std::static_pointer_cast<UnitClass>(object));
            }
        if (builders.empty() && army.empty())
            continue;
        const std::string next = python::extract<std::string>(m_city.attr("next_building")(counts));
        bool expanded = false;
        for (const auto& builder : builders) {
            if (builder->getUnitProduction() && player.getCredits() > 500 && army.size() < 24)
                builder->queueUnit(player);
            const auto& options = builder->constructionOptions();
            const auto it = std::find_if(options.begin(), options.end(),
                [&](const auto& plan) { return plan.structure == next; });
            if (expanded || it == options.end() || !builder->canBuild(it-options.begin()))
                continue;
            const auto origin = builder->getPosition();
            for (int radius = 1; radius <= 12 && !expanded; ++radius)
                for (int y = -radius; y <= radius && !expanded; ++y)
                    for (int x = -radius; x <= radius && !expanded; ++x)
                        if (std::max(std::abs(x),std::abs(y)) == radius)
                            expanded = builder->placeBuilding(player, origin+SPoint(x,y), it-options.begin());
        }
        if (m_elapsed >= m_firstRaid && army.size() >= 3 && objective)
            for (const auto& unit : army)
                if (!unit->getStatus(STATUS_MOVING | STATUS_ATTACKING))
                    unit->orderAttack(objective);
    }
}

void GameMan::updateCity(float dt)
{
    m_cityClock += dt;
    if (m_cityClock < m_cityDayLength)
        return;
    python::list buildings;
    for (const auto& [type, objects] : m_objects) {
        if (!(type & OBJECT_STRUCTURE))
            continue;
        for (const auto& [id, object] : objects) {
            if (object->getStatus(STATUS_DESTROYED))
                continue;
            const auto tile = object->getPosition();
            const auto& name = object->getObjectName();
            int power = static_cast<StructureClass&>(*object).getPowerRequirement();
            if (power < 0) {
                const int fullHealth = std::max(1, object->maxHealth());
                const int rounding = name == "Windtrap" ? 0 : fullHealth / 2;
                power = -(std::abs(power) * object->getHealth() + rounding) / fullHealth;
            }
            buildings.append(python::make_tuple(id, name, object->getOwner().getHouse(), tile.x, tile.y, power));
        }
    }
    python::list roads;
    for (const auto& tile : m_cityRoads)
        roads.append(python::make_tuple(tile.x, tile.y));
    while (m_cityClock >= m_cityDayLength) {
        m_cityClock -= m_cityDayLength;
        const python::dict ledger = python::extract<python::dict>(m_city.attr("advance")(buildings, roads));
        for (auto& player : m_players) {
            const int house = player.getHouse();
            if (ledger.has_key(house)) {
                const auto line = ledger[house];
                player.settleCityBudget(python::extract<int>(line[0]), python::extract<int>(line[1]));
            }
        }
    }
    m_districts.clear();
    const python::dict samples = python::extract<python::dict>(m_city.attr("environment"));
    const python::list ids = samples.keys();
    for (int i = 0; i < python::len(ids); ++i) {
        const uint32_t id = python::extract<uint32_t>(ids[i]);
        auto structure = std::static_pointer_cast<StructureClass>(getObject(id));
        const auto value = samples[id];
        m_districts.emplace(id, District{python::extract<int>(value[0]), python::extract<int>(value[1]),
                                        python::extract<int>(value[2]), python::extract<int>(value[3]),
                                        python::extract<int>(value[4])});
        structure->setCityFrame(python::extract<int>(m_city.attr("sprite_frame")(id, structure->getObjectName())));
    }
    const python::dict traffic = python::extract<python::dict>(m_city.attr("traffic"));
    for (const auto& tile : m_cityRoads)
        m_map->getCell(tile)->roadTraffic = python::extract<int>(traffic.get(python::make_tuple(tile.x, tile.y), 0));
}
