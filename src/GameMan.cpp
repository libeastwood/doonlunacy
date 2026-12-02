#include "Definitions.h"

#include <boost/algorithm/string/predicate.hpp>
#include <boost/algorithm/string/trim.hpp>
#include <array>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <eastwood/IniFile.h>
#include <eastwood/IStream.h>

#include "GameMan.h"
#include "Gfx.h"
#include "ResMan.h"
#include "PythonObjects.h"

#include "objects/BuilderClass.h"
#include "objects/Harvester.h"
#include "objects/StructureClass.h"
#include "objects/RefineryClass.h"
#include "objects/AirUnit.h"
#include "objects/GroundUnit.h"
#include "objects/CitySandworm.h"
#include "objects/InfantryClass.h"

namespace {
std::string cityObjectName(const std::string& name)
{
    static const std::map<std::string, std::string> aliases{
        {"Gun-Turret", "Turret"}, {"Rocket-Turret", "R-Turret"}, {"Heavy Factory", "Heavy Fctry"},
        {"Hightech Factory", "Hi-Tech"}, {"House IX", "IX"}, {"Light Factory", "Light Fctry"},
        {"Starport", "Star Port"}};
    const auto it = aliases.find(name);
    return it == aliases.end() ? name : it->second;
}
constexpr int fullScenarioHealth = 256;
constexpr const char* houseNames[] = {"Atreides", "Ordos", "Harkonnen", "Sardaukar", "Fremen", "Mercenary"};

int scenarioNumber(const std::string& field, int minimum, int maximum, int fallback)
{
    char* end = nullptr;
    const char* start = field.c_str();
    const long value = std::strtol(start, &end, 10);
    if (start == end || *end != '\0' || value < minimum || value > maximum)
        return fallback;
    return static_cast<int>(value);
}

std::string scenarioField(std::istream& entry)
{
    std::string field;
    std::getline(entry, field, ',');
    return boost::trim_copy(field);
}

HOUSETYPE scenarioHouse(const std::string& field)
{
    for (int house = 0; house < NUM_HOUSES; ++house)
        if (boost::iequals(field, houseNames[house]))
            return static_cast<HOUSETYPE>(house);

    LOG(LV_WARNING, "GameMan", "LoadScenario: invalid house name %s", field.c_str());
    return HOUSE_ATREIDES;
}
}

uint8_t lookDist[11];

GameMan::GameMan()
{
    lookDist[0] = 10; 
    lookDist[1] = 10;
    lookDist[2] = 9;
    lookDist[3] = 9;
    lookDist[4] = 9;
    lookDist[5] = 8;
    lookDist[6] = 8;
    lookDist[7] = 7;
    lookDist[8] = 6;
    lookDist[9] = 4;
    lookDist[10] = 1;

    Init();
}

GameMan::~GameMan()
{
    Clear();
}

void GameMan::AddPlayer(HOUSETYPE House, bool ai, int team, int credits)
{
    if (m_players.size() > (unsigned)House)
    {
	LOG(LV_ERROR, "GameMan" , "Trying to create already existing player!");
	exit(EXIT_FAILURE);
    }

    m_players.emplace_back(House, House, House, credits, team, ai);

    m_players[House].assignMapPlayerNum(House);
}

void GameMan::Init()
{
    m_objectIDCounter = 0;
}

void GameMan::Clear()
{
    m_objects.clear();
    delete m_map;
    m_map = nullptr;
    m_players.clear();
    m_reinforcements.clear();
    m_nextHarvesterCheck = 15;
    m_campaignMission = 0;
    m_localStartedWithUnits = false;
    m_city = python::object();
    m_cityForces = {};
    m_cityPrices.clear();
    m_cityClock = 0;
    m_cityPlanePurchase = true;
    m_cityPlaneFreePerAirport = true;
    m_cityPlaneBuildTime = true;
    m_cityRoads.clear();
    m_districts.clear();
    m_breach.reset();
    m_breachText.clear();
    m_noticeUntil = 0;
    m_natives.reset();
    m_firstRaid = 0;
    m_nextCityAI = 15;
    cityBriefing.clear();
    cityVictory.clear();
    cityDefeat.clear();
}

ObjectPtr GameMan::getObject(uint32_t objectID) {
    ObjectPtr object;
    for(ObjectTypeMap::const_iterator iter = getObjectsBegin(); iter != getObjectsEnd(); iter++)
    {
	ObjectMap::const_iterator objMap = (*iter).second.find(objectID);
	if(objMap != (*iter).second.end())
	    return objMap->second;
    }

    return object;
}

uint32_t GameMan::addObject(ObjectPtr object) {
    uint32_t objectID = ++m_objectIDCounter,
	     objectType = object->getAttributes();

    if(m_objects.find(objectType) == m_objects.end())
	m_objects[objectType] = ObjectMap();
    m_objects[objectType][objectID] = object;
    object->setObjectID(objectID);


    return objectID;
}

void GameMan::removeObject(uint32_t objectID)
{
    for (auto& group : m_objects)
    {
        if (group.second.erase(objectID))
        {
            if (m_map)
                m_map->removeObjectFromMap(objectID);
            return;
        }
    }
}

ObjectPtr GameMan::createObject(std::string itemName, const PlayerClass& Owner)
{
    std::string objectClass;
    ObjectPtr newObject;
    try {
	objectClass = getPyObjectType(DataCache::Instance()->getPyObject("objects", itemName));
    }
    catch(python::error_already_set const &)
    {
	PyErr_Print();
    }

    if(objectClass == "AirUnit")
	newObject.reset(new AirUnit(Owner, itemName));
    else if ((m_campaignMission || isCityGame()) && objectClass == "GroundUnit" && itemName == "Harvester")
        newObject.reset(new Harvester(Owner));
    else if (isCityGame() && objectClass == "GroundUnit" && itemName == "Sandworm")
        newObject = std::make_shared<CitySandworm>(Owner);
    else if(objectClass == "GroundUnit")
	newObject.reset(new GroundUnit(Owner, itemName));
    else if(objectClass == "InfantryUnit")
	newObject.reset(new InfantryClass(Owner, itemName));
    else if(objectClass == "Object")
	newObject.reset(new ObjectClass(Owner, itemName));
    /*    else if(objectClass == "Unit")
	  newObject = new UnitClass(Owner, itemName);
	  */
    else if(objectClass == "Builder")
	newObject.reset(new BuilderClass(Owner, itemName));
    else if(objectClass == "Structure" && itemName == "Refinery")
        newObject.reset(new RefineryClass(Owner));
    else if(objectClass == "Structure")
	newObject.reset(new StructureClass(Owner, itemName));
    else
	LOG(LV_ERROR, "GameMan", "createObject: item %s, %s unknown type!", itemName.c_str(), objectClass.c_str());

    if (newObject)
        addObject(newObject);

    return newObject;
}

bool GameMan::LoadScenario(std::string scenarioName, HOUSETYPE localHouse, bool computerOpponents, int mission,
                           bool city, CityDifficulty difficulty, bool secondHuman)
{
    auto* resources = ResMan::Instance();
    if (!resources->exists(scenarioName))
    {
        LOG(LV_ERROR, "GameMan", "Cannot find scenario %s", scenarioName.c_str());
        return false;
    }

    eastwood::IniFile scenario(resources->getFile(scenarioName));
    int seed = scenario.getIntValue("MAP", "Seed", -1);
    const bool cityMap = city && scenario.getIntValue("BASIC", "Version", 1) == 2;
    int scenarioWidth = 64, scenarioHeight = 64;
    std::vector<std::string> rows;
    if (cityMap) {
        scenarioWidth = scenario.getIntValue("MAP", "SizeX", 0);
        scenarioHeight = scenario.getIntValue("MAP", "SizeY", 0);
        if (scenarioWidth < 1 || scenarioWidth > 512 || scenarioHeight < 1 || scenarioHeight > 512)
            return false;
        for (int y = 0; y < scenarioHeight; ++y) {
            char key[4];
            std::snprintf(key, sizeof(key), "%03d", y);
            auto row = scenario.getStringValue("MAP", key);
            if (row.size() != static_cast<std::size_t>(scenarioWidth) ||
                row.find_first_not_of("-^%@~+") != std::string::npos)
                return false;
            rows.push_back(std::move(row));
        }
    } else if (seed == -1)
    {
        LOG(LV_ERROR, "GameMan", "Cannot find seed in %s", scenarioName.c_str());
        return false;
    }

    int tacticalPos = scenario.getIntValue("BASIC", "TacticalPos", 0);
    std::string fields = scenario.getStringValue("MAP", "Field");
    std::string blooms = scenario.getStringValue("MAP", "Bloom");

    Clear();
    m_campaignMission = mission;
    int enemyStrength = 1000;
    if (city) {
        m_cityTech = std::clamp(scenario.getIntValue("BASIC", "TechLevel", 8), 1, 9);
        const auto rules = python::import("city");
        m_city = rules.attr("City")();
        uint32_t strategySeed = static_cast<uint32_t>(seed);
        if (cityMap) {
            // Hash terrain bytes so renamed copies of a map keep the same strategies.
            strategySeed = 2166136261u;
            for (const auto& row : rows)
                for (unsigned char tile : row)
                    strategySeed = (strategySeed ^ tile) * 16777619u;
        }
        initCityForces(strategySeed);
        if (cityMap) {
            if (computerOpponents)
                enemyStrength = cityEnemyStrength(difficulty,
                    boost::trim_copy(scenario.getStringValue("DIFFICULTY", cityDifficultyName(difficulty))),
                    boost::trim_copy(scenario.getStringValue("DIFFICULTY", "Easy")));
            const int minutesToRaid = std::clamp(scenario.getIntValue("EVENTS", "FirstEnemyAttack", 0), 0, 120);
            // Authored timers are quantized to 16 ms DuneCity game cycles.
            const auto raidCycles = int64_t(minutesToRaid) * 60000 / 16 * 1000 / enemyStrength;
            m_firstRaid = static_cast<float>(raidCycles * 16) / 1000;
            std::string event = scenario.getStringValue("EVENTS", "Breach1");
            std::replace(event.begin(), event.end(), ',', ' ');
            std::istringstream fields(event);
            Breach breach{};
            int minutes = 0;
            if (fields >> minutes >> breach.x >> breach.y >> breach.width >> breach.height >> breach.worms &&
                minutes >= 0 && minutes <= 65535 && breach.x >= 0 && breach.y >= 0 &&
                breach.width > 0 && breach.height > 0 && breach.x < scenarioWidth && breach.y < scenarioHeight &&
                breach.width <= scenarioWidth && breach.height <= scenarioHeight && breach.worms >= 0 &&
                breach.worms <= 16) {
                breach.seconds = minutes * 60;
                m_breach = breach;
                m_breachText = scenario.getStringValue("EVENTS", "Breach1Message");
            }
            python::dict goals;
            for (const char* key : {"Population", "Credits", "MaxCrime", "MinLandValue", "MaxPollution"})
                if (const int value = scenario.getIntValue("OBJECTIVES", key, -1); value >= 0)
                    goals[key] = value;
            m_city.attr("goals") = goals;
            m_city.attr("hold_seconds") = scenario.getIntValue("OBJECTIVES", "HoldSeconds", 30);
            cityBriefing = scenario.getStringValue("BRIEFING", "Name") + ". " + scenario.getStringValue("BRIEFING", "Text");
            if (computerOpponents && raidCycles > 0) {
                const int seconds = static_cast<int>(raidCycles * 16 / 1000);
                cityBriefing += " Enemy raids can begin after " + std::to_string(seconds / 60) + "m " +
                               std::to_string(seconds % 60) + "s.";
            }
            cityVictory = scenario.getStringValue("BRIEFING", "Win");
            cityDefeat = scenario.getStringValue("BRIEFING", "Lose");
        }
        m_cityDayLength = python::extract<double>(rules.attr("DAY_SECONDS"));
        if (!(m_cityDayLength > 0))
            throw std::invalid_argument("City day length must be positive");
    }
    m_elapsed = 0;
    m_objective = {scenario.getIntValue("BASIC", "WinFlags", 0),
                   scenario.getIntValue("BASIC", "LoseFlags", 0),
                   scenario.getIntValue(houseNames[localHouse], "Quota", 0),
                   60.0f * scenario.getIntValue("BASIC", "TimeOut", 0)};
    m_tacticalPos = SPoint(tacticalPos % scenarioWidth, tacticalPos / scenarioWidth);
    m_map = cityMap ? MapGenerator::Instance()->createCityMap(rows)
                    : MapGenerator::Instance()->createOldMap(fields, seed, blooms);
    m_localHouse = localHouse;
    m_players.reserve(NUM_HOUSES);
    for (int house = 0; house < NUM_HOUSES; ++house)
    {
        const auto field = boost::trim_copy(scenario.getStringValue(houseNames[house], "Credits"));
        int credits = scenarioNumber(field, 0, std::numeric_limits<int>::max(), DEFAULT_STARTINGCREDITS);
        const bool computer = computerOpponents && house != localHouse && !(secondHuman && house == HOUSE_HARKONNEN);
        if (computer && enemyStrength != 1000) {
            const int64_t scaled = int64_t(credits) * enemyStrength / 1000;
            credits = static_cast<int>(std::min<int64_t>((scaled + 50) / 100 * 100, std::numeric_limits<int>::max()));
        }
        AddPlayer(static_cast<HOUSETYPE>(house), computer,
                  house == localHouse ? 1 : 2, credits);
    }

    std::optional<SPoint> startingYard, startingMCV;
    for (const std::string section : {"UNITS", "STRUCTURES"})
    {
        const bool units = section == "UNITS";
        auto entries = scenario.KeyList_Open(section);
        while (!scenario.KeyList_EOF(entries))
        {
            const std::string key = scenario.KeyList_GetNextKey(&entries);
            std::istringstream entry(scenario.getStringValue(section, key));
            const std::string houseName = scenarioField(entry);
            const std::string rawName = scenarioField(entry);
            const std::string item = cityMap ? cityObjectName(rawName) : rawName;
            std::string health, position;
            const bool terrain = !units && key.compare(0, 3, "GEN") == 0;
            if (terrain)
                position = key.substr(3);
            else
            {
                health = scenarioField(entry);
                position = scenarioField(entry);
            }

            const int tile = scenarioNumber(position, 0, scenarioWidth * scenarioHeight - 1, -1);
            if (tile < 0 || houseName.empty() || item.empty())
            {
                LOG(LV_WARNING, "GameMan", "LoadScenario: invalid %s entry %s",
                    section.c_str(), key.c_str());
                continue;
            }

            PlayerClass& player = m_players[scenarioHouse(houseName)];
            const UPoint coords(tile % scenarioWidth, tile / scenarioWidth);
            if (terrain)
            {
                if (cityMap && item == "Road")
                    addCityRoad(coords, player.getHouse());
                else if (item == "Concrete")
                    player.placeStructure(INVALID_POS, INVALID_POS, "Slab1", coords);
                else if (item == "Wall")
                    player.placeStructure(INVALID_POS, INVALID_POS, "Wall", coords);
                continue;
            }

            const int initialHealth = scenarioNumber(health, 0, fullScenarioHealth, fullScenarioHealth);
            if (initialHealth == 0)
                continue;

            const ObjectPtr object = units ? player.placeUnit(item, coords)
                : player.placeStructure(INVALID_POS, INVALID_POS, item, coords);
            if (!object)
            {
                LOG(LV_WARNING, "GameMan", "LoadScenario: cannot place %s at tile %d", item.c_str(), tile);
                continue;
            }

            if (cityMap && player.getHouse() == localHouse) {
                if (item == "Const Yard" && !startingYard)
                    startingYard = coords;
                if (item == "MCV" && !startingMCV)
                    startingMCV = coords;
            }
            object->setStartingHealth(static_cast<float>(initialHealth) / fullScenarioHealth);
            if (units)
            {
                if (player.getHouse() == m_localHouse)
                    m_localStartedWithUnits = true;
                const int bearing = scenarioNumber(scenarioField(entry), 0, 255, -1);
                if (bearing >= 0)
                {
                    // Scenario bearings turn clockwise from north in 256 steps.
                    const int octant = (bearing + 16) / 32;
                    static_cast<UnitClass&>(*object).setAngle((UP + NUM_ANGLES - octant) % NUM_ANGLES);
                }
            }
        }
        scenario.KeyList_Close(&entries);
    }
    if (cityMap && !tacticalPos && (startingYard || startingMCV)) {
        const SPoint start = startingYard ? *startingYard : *startingMCV;
        m_tacticalPos = SPoint(std::max(0, start.x - 6), std::max(0, start.y - 5));
    }
    if (m_campaignMission || cityMap) {
        auto entries = scenario.KeyList_Open("REINFORCEMENTS");
        while (!scenario.KeyList_EOF(entries)) {
            const auto key = scenario.KeyList_GetNextKey(&entries);
            std::istringstream entry(scenario.getStringValue("REINFORCEMENTS", key));
            const auto house = scenarioField(entry);
            auto unit = scenarioField(entry);
            const auto location = scenarioField(entry);
            auto minutes = scenarioField(entry);
            const bool repeat = minutes.ends_with('+') || scenarioField(entry) == "+";
            if (minutes.ends_with('+'))
                minutes.pop_back();
            const int delay = scenarioNumber(minutes, 1, 65535, 0);
            const bool enemyBase = boost::iequals(location, "Enemybase");
            if (!delay || house.empty() || unit.empty() ||
                (!enemyBase && !boost::iequals(location, "Homebase"))) {
                LOG(LV_WARNING, "GameMan", "Invalid reinforcement %s", key.c_str());
                continue;
            }
            // The retail scenarios use both spellings.
            if (boost::iequals(unit, "Devistator"))
                unit = "Devastator";
            const auto side = std::find_if(std::begin(houseNames), std::end(houseNames),
                [&](const char* name) { return boost::iequals(name, house); });
            if (side == std::end(houseNames))
                continue;
            const float seconds = delay * 60.0f;
            m_reinforcements.push_back({static_cast<HOUSETYPE>(side - houseNames), unit,
                                        enemyBase, seconds, repeat ? seconds : 0.0f});
        }
        scenario.KeyList_Close(&entries);
    }
    return true;
}

/*
   void GameMan::Select(List* objectList)
   {

   }
   */

void GameMan::TakeMapScreenshot(std::string filename)
{
    int w = m_map->w;
    int h = m_map->h;
    Image img(UPoint(w * 16, h * 16));


    for (int i = 0 ; i < w; i++)
	for (int j = 0 ; j < h; j++)
	    m_map->getCell(UPoint(i, j))->draw(img, SPoint(16*i, 16*j));

    img.saveBMP(filename);

}

/*
   void GameMan::Unselect(List* objectList)
   {

   }
   */
SkirmishOutcome GameMan::getSkirmishOutcome() const
{
    if (m_players.empty())
        return SkirmishOutcome::Draw;

    const int localTeam = m_players[m_localHouse].getTeam();
    bool localAssetsRemain = false;
    bool localUnitsRemain = false;
    bool localProductionRemains = false;
    bool localProjectilesRemain = false;
    bool opponentAssetsRemain = false;
    for (const auto& group : m_objects)
    {
        for (const auto& entry : group.second)
        {
            const ObjectPtr& object = entry.second;
            if (object->getStatus(STATUS_DESTROYED))
                continue;

            if (object->getOwner().getTeam() == localTeam)
            {
                localAssetsRemain |= object->hasAttribute(OBJECT_UNIT | OBJECT_STRUCTURE);
                localUnitsRemain |= object->hasAttribute(OBJECT_UNIT);
                localProjectilesRemain |= object->hasAttribute(OBJECT_WEAPON);
                if (object->hasAttribute(OBJECT_BUILDER) && object->getOwner() == LocalPlayer())
                    localProductionRemains |= static_cast<const BuilderClass&>(*object).canProduceUnit();
            }
            else
                opponentAssetsRemain |= object->hasAttribute(OBJECT_UNIT | OBJECT_STRUCTURE);

            if (localUnitsRemain && opponentAssetsRemain)
                return SkirmishOutcome::Ongoing;
        }
    }

    if (!opponentAssetsRemain)
        return localAssetsRemain ? SkirmishOutcome::Victory : SkirmishOutcome::Draw;

    // Finish after the last shot has resolved so it can still decide the battle.
    if (!localAssetsRemain ||
        (m_localStartedWithUnits && !localUnitsRemain && !localProjectilesRemain && !localProductionRemains))
        return SkirmishOutcome::Defeat;

    return SkirmishOutcome::Ongoing;
}

SkirmishOutcome GameMan::getCampaignOutcome() const
{
    bool friendlyBase = false;
    bool enemyBase = false;
    for (const auto& [attributes, objects] : m_objects) {
        if (!(attributes & OBJECT_STRUCTURE))
            continue;
        for (const auto& [id, object] : objects) {
            if (object->getStatus(STATUS_DESTROYED) || !countsAsCampaignBase(object->getObjectName()))
                continue;
            if (object->getOwner() == LocalPlayer())
                friendlyBase = true;
            else
                enemyBase = true;
        }
    }
    return m_objective.evaluate(friendlyBase, enemyBase, LocalPlayer().getStoredSpice(), m_elapsed);
}

bool GameMan::deployReinforcement(const Reinforcement& wave)
{
    const auto& owner = m_players[wave.house];
    ObjectPtr anchor;
    int bestPriority = -1;
    for (const auto& [attributes, objects] : m_objects) {
        if (!(attributes & (OBJECT_UNIT | OBJECT_STRUCTURE)))
            continue;
        for (const auto& [id, object] : objects) {
            const auto& side = object->getOwner();
            if (object->getStatus(STATUS_DESTROYED) ||
                (wave.enemyBase ? side.getTeam() == owner.getTeam() : side != owner))
                continue;
            const auto& name = object->getObjectName();
            int priority = (attributes & OBJECT_STRUCTURE) ? 1 : 0;
            if (priority && !countsAsCampaignBase(name))
                continue;
            if (name == "Const Yard")
                priority = 2;
            if (priority > bestPriority) {
                anchor = object;
                bestPriority = priority;
            }
        }
    }
    if (!anchor)
        return false;

    const SPoint center = anchor->getCombatPosition() / BLOCKSIZE;
    const int start = wave.enemyBase ? 6 : 3;
    for (int radius = start; radius <= start + 8; ++radius) {
        const int perimeter = radius * 8;
        const int offset = getRandom<int>(0, perimeter - 1);
        for (int i = 0; i < perimeter; ++i) {
            const int index = (offset + i) % perimeter;
            const int side = index / (2 * radius), step = index % (2 * radius);
            const SPoint edges[] = {SPoint(-radius + step, -radius), SPoint(radius, -radius + step),
                                    SPoint(radius - step, radius), SPoint(-radius, radius - step)};
            const auto tile = center + edges[side];
            if (!m_map->cellExists(tile))
                continue;
            auto* cell = m_map->getCell(tile);
            if (!cell->isMountain() && !cell->hasAGroundObject()) {
                // Unknown mod units are rejected by placeUnit; do not retry them forever.
                owner.placeUnit(wave.unit, tile);
                return true;
            }
        }
    }
    return false;
}

void GameMan::updateCampaignSupport()
{
    std::erase_if(m_reinforcements, [this](Reinforcement& wave) {
        if (m_elapsed < wave.due)
            return false;
        if (!deployReinforcement(wave)) {
            wave.due = m_elapsed + 5;
            return false;
        }
        if (!wave.repeat)
            return true;
        wave.due += wave.repeat;
        return false;
    });

    if (m_elapsed < m_nextHarvesterCheck)
        return;
    m_nextHarvesterCheck = m_elapsed + 15;
    std::array<bool, NUM_HOUSES> harvesting{};
    std::array<RefineryClass*, NUM_HOUSES> refineries{};
    for (const auto& [attributes, objects] : m_objects)
        for (const auto& [id, object] : objects) {
            if (object->getStatus(STATUS_DESTROYED))
                continue;
            const auto house = object->getOwner().getHouse();
            if (object->getObjectName() == "Harvester")
                harvesting[house] = true;
            else if (!refineries[house])
                refineries[house] = dynamic_cast<RefineryClass*>(object.get());
        }
    for (int house = 0; house < NUM_HOUSES; ++house)
        if (refineries[house] && !harvesting[house])
            refineries[house]->requestHarvester();
}

void GameMan::Update(float dt, bool advanceBattle)
{
    if ((m_campaignMission || isCityGame()) && advanceBattle) {
        m_elapsed += dt;
        updateCampaignSupport();
    }
    if (advanceBattle && isCityGame()) {
        updateCityEvents();
        updateCity(dt);
        updateCityOpponents();
        if (!cityBriefing.empty())
            m_city.attr("check_goals")(static_cast<int>(m_localHouse), LocalPlayer().getCredits(), dt);
    }
    // Objects created during an update start ticking on the next frame.
    const uint32_t lastObject = m_objectIDCounter;
    for (auto& group : m_objects)
    {
        auto& objects = group.second;
        for (auto object = objects.begin(); object != objects.end() && object->first <= lastObject;)
        {
            if (object->second->clearObject())
            {
                if (m_map && !(group.first & OBJECT_WEAPON))
                    m_map->removeObjectFromMap(object->first);
                object = objects.erase(object);
            }
            else
            {
                if (advanceBattle || object->second->getStatus(STATUS_DESTROYED))
                    object->second->update(dt);
                ++object;
            }
        }
    }
}
