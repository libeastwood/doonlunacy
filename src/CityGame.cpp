#include "GameMan.h"
#include "Log.h"
#include "PythonObjects.h"
#include <numeric>
#include "objects/BuilderClass.h"

#include <algorithm>
#include <cstdlib>

std::string GameMan::cityCaption(int page) const
{
    if (m_noticeUntil > m_elapsed)
        return "Shield Wall breached";
    // Battle verification also hashes this caption in non-city campaigns.
    if (!isCityGame())
        return {};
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

bool GameMan::cityHasPower(int house) const
{
    return python::extract<bool>(m_city.attr("budgets")[house].attr("powered"));
}

int GameMan::policeFunding() const
{
    return python::extract<int>(m_city.attr("budgets")[static_cast<int>(m_localHouse)].attr("police"));
}

void GameMan::changePoliceFunding(int delta)
{
    m_city.attr("set_police")(static_cast<int>(m_localHouse), policeFunding() + delta);
}

bool GameMan::isLocalCityMCV(const ObjectPtr& unit) const
{
    return isCityGame() && unit && unit->getObjectName() == "MCV" && unit->getOwner() == LocalPlayer();
}

bool GameMan::deployCityMCV(const ObjectPtr& unit)
{
    if (!isLocalCityMCV(unit) || unit->getStatus(STATUS_DESTROYED | STATUS_MOVING | STATUS_PICKEDUP))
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

namespace {
template<typename Array>
void readCityArray(Array& result, const python::object& values)
{
    if (python::len(values) != static_cast<int>(result.size()))
        throw std::invalid_argument("Wrong number of QuantBot composition entries");
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = python::extract<typename Array::value_type>(values[i]);
}
}

void GameMan::initCityForces(uint32_t seed)
{
    const auto ai = python::import("city_ai");
    const auto buildings = python::import("city_buildings");
    const python::dict plans = python::extract<python::dict>(buildings.attr("unit_plans"));
    for (const auto& key : getPyObjectVector<std::string>(plans.keys()))
        m_cityPrices[key] = python::extract<int>(plans[key][1]);
    m_cityPrices["Raider"] = m_cityPrices.at("Raider Trike");
    m_cityPrices["Troopers"] = m_cityPrices.at("Trooper");
    m_cityPrices["Infantry"] = m_cityPrices.at("Soldier");
    m_cityPrices["Const Yard"] = 400;
    for (const auto& row : getPyObjectVector<python::object>(buildings.attr("construction")))
        m_cityPrices[python::extract<std::string>(row[0])] = python::extract<int>(row[1]);
    QuantBotStrategy::Settings settings;
    const std::string mode = python::extract<std::string>(ai.attr("strategy_mode"));
    const std::string mix = python::extract<std::string>(ai.attr("mix_weights"));
    const std::string tempo = python::extract<std::string>(ai.attr("tempo_weights"));
    if (!QuantBotStrategy::parseMode(mode, settings) ||
        (!mix.empty() && !QuantBotStrategy::parseWeights(mix, settings.mixWeights)) ||
        (!tempo.empty() && !QuantBotStrategy::parseWeights(tempo, settings.tempoWeights)))
        throw std::invalid_argument("Invalid QuantBot strategy settings in city_ai.py");

    for (int house = 0; house < NUM_HOUSES; ++house) {
        auto& forces = m_cityForces[house];
        forces.seed = seed;
        forces.house = house;
        forces.tech = m_cityTech;
        const auto setup = ai.attr("house_setup")(house, m_cityTech);
        readCityArray(forces.opening, setup[0]);
        readCityArray(forces.tuned, setup[1]);
        readCityArray(forces.potential, setup[2]);
        for (size_t i = 0; i < forces.units.size(); ++i)
            forces.prices[i] = m_cityPrices.at(std::string(forces.units[i]));
        forces.choice = QuantBotStrategy::pick(settings, seed, house,
                                               QuantBotStrategy::eligibleMixes(forces.potential, true));
    }
}

void GameMan::recordCityDamage(const ObjectClass& target, const ObjectPtr& attacker, int damage, bool lost)
{
    const auto price = m_cityPrices.find(target.getObjectName());
    if (price == m_cityPrices.end() || target.maxHealth() <= 0)
        return;
    const auto victim = CityForces::slot(target.getObjectName());
    if (lost && victim < CityForces::units.size())
        m_cityForces[target.getOwner().getHouse()].losses[victim] += price->second;
    if (!attacker || target.getOwner().getTeam() == attacker->getOwner().getTeam())
        return;
    const auto shooter = CityForces::slot(attacker->getObjectName());
    if (shooter < CityForces::units.size())
        m_cityForces[attacker->getOwner().getHouse()].reward[shooter] +=
            static_cast<int64_t>(price->second) * damage / target.maxHealth();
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
        auto& forces = m_cityForces[player.getHouse()];
        CityForces::Weights owned{}, enemy{};
        CityForces::Slots fieldable{};
        int infantryValue = 0, armyValue = 0;
        python::dict counts;
        std::vector<std::shared_ptr<BuilderClass>> builders;
        std::vector<std::shared_ptr<UnitClass>> army;
        for (const auto& [type, objects] : m_objects)
            for (const auto& [id, object] : objects) {
                if (object->getStatus(STATUS_DESTROYED))
                    continue;
                const auto& name = object->getObjectName();
                const auto index = CityForces::slot(name);
                if (object->getOwner() != player) {
                    if (index < enemy.size() && object->getOwner().getTeam() != player.getTeam() &&
                        m_map->getCell(object->getPosition())->isExplored(player.getPlayerNumber()))
                        enemy[index] += forces.prices[index];
                    continue;
                }
                counts[name] = python::extract<int>(counts.get(name,0))() + 1;
                if (type & OBJECT_BUILDER) {
                    const auto builder = std::static_pointer_cast<BuilderClass>(object);
                    builders.push_back(builder);
                    for (const auto& recipe : builder->unitOptions()) {
                        const auto slot = CityForces::slot(recipe.unit);
                        if (slot < fieldable.size() && builder->hasPrerequisite(recipe))
                            fieldable[slot] = true;
                    }
                    if (const auto* queued = builder->queuedUnit()) {
                        const auto slot = CityForces::slot(queued->unit);
                        if (slot < owned.size())
                            owned[slot] += queued->cost;
                        else if (queued->unit == "Trooper" || queued->unit == "Soldier")
                            infantryValue += queued->cost;
                    }
                } else if ((type & OBJECT_UNIT) && object->hasWeapons()) {
                    army.push_back(std::static_pointer_cast<UnitClass>(object));
                    const auto price = m_cityPrices.find(name);
                    if (price != m_cityPrices.end()) {
                        armyValue += price->second;
                        if (object->hasAttribute(OBJECT_INFANTRY))
                            infantryValue += price->second;
                    }
                    if (index < owned.size())
                        owned[index] += forces.prices[index];
                }
            }
        if (builders.empty() && army.empty())
            continue;
        const auto target = forces.composition(fieldable, owned, enemy);
        const auto& pace = forces.tempo(m_elapsed);
        const auto& style = QuantBotStrategy::profile(forces.choice.mix);
        const std::string next = python::extract<std::string>(m_city.attr("next_building")(counts, pace.lightFirst));
        bool expanded = false;
        for (const auto& builder : builders) {
            if (!builder->isProducingUnit() && !builder->unitOptions().empty() && player.getCredits() > 500) {
                CityForces::Slots available{};
                std::array<size_t, UnitMixPolicy::kSlots> optionsBySlot{};
                for (size_t i = 0; i < builder->unitOptions().size(); ++i) {
                    const auto& recipe = builder->unitOptions()[i];
                    if (!builder->canProduceUnit(i))
                        continue;
                    const auto slot = CityForces::slot(recipe.unit);
                    if (slot < available.size()) {
                        available[slot] = true;
                        optionsBySlot[slot] = i;
                    } else if ((recipe.unit == "Trooper" || recipe.unit == "Soldier") &&
                               (army.empty() || !std::any_of(fieldable.begin(), fieldable.end(), [](bool v) { return v; }) ||
                                100LL * infantryValue < int64_t(armyValue) * std::max(15, style.infantryPercent))) {
                        if (builder->queueUnit(player, i))
                            infantryValue += recipe.cost;
                    }
                }
                const auto slot = UnitMixPolicy::nextExistingSlot(target, owned, forces.prices, available);
                if (slot < available.size() && builder->queueUnit(player, optionsBySlot[slot]))
                    owned[slot] += forces.prices[slot];
            }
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
        if (m_elapsed < m_firstRaid || !objective)
            continue;
        std::vector<UnitClass*> ready;
        int readyValue = 0;
        for (const auto& unit : army)
            if (!unit->getStatus(STATUS_MOVING | STATUS_ATTACKING)) {
                ready.push_back(unit.get());
                const auto price = m_cityPrices.find(unit->getObjectName());
                if (price != m_cityPrices.end())
                    readyValue += price->second;
            }
        if (forces.ready(ready.size(), readyValue, armyValue, m_elapsed)) {
            for (auto* unit : ready)
                unit->orderAttack(objective);
            forces.launched = true;
        }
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
