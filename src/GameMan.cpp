#include "Definitions.h"

#include <boost/algorithm/string/predicate.hpp>
#include <boost/algorithm/string/trim.hpp>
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
#include "objects/InfantryClass.h"

namespace {
constexpr int scenarioWidth = 64;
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
    m_localStartedWithUnits = false;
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
    else if (m_campaignMission && objectClass == "GroundUnit" && itemName == "Harvester")
        newObject.reset(new Harvester(Owner));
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

bool GameMan::LoadScenario(std::string scenarioName, HOUSETYPE localHouse, bool computerOpponents, int mission)
{
    auto* resources = ResMan::Instance();
    if (!resources->exists(scenarioName))
    {
        LOG(LV_ERROR, "GameMan", "Cannot find scenario %s", scenarioName.c_str());
        return false;
    }

    eastwood::IniFile scenario(resources->getFile(scenarioName));
    int seed = scenario.getIntValue("MAP", "Seed", -1);
    if (seed == -1)
    {
        LOG(LV_ERROR, "GameMan", "Cannot find seed in %s", scenarioName.c_str());
        return false;
    }

    int tacticalPos = scenario.getIntValue("BASIC", "TacticalPos", 0);
    std::string fields = scenario.getStringValue("MAP", "Field");
    std::string blooms = scenario.getStringValue("MAP", "Bloom");

    Clear();
    m_campaignMission = mission;
    m_elapsed = 0;
    m_objective = {scenario.getIntValue("BASIC", "WinFlags", 0),
                   scenario.getIntValue("BASIC", "LoseFlags", 0),
                   scenario.getIntValue(houseNames[localHouse], "Quota", 0),
                   60.0f * scenario.getIntValue("BASIC", "TimeOut", 0)};
    m_tacticalPos = SPoint(tacticalPos % scenarioWidth, tacticalPos / scenarioWidth);
    m_map = MapGenerator::Instance()->createOldMap(fields, seed, blooms);
    m_localHouse = localHouse;
    m_players.reserve(NUM_HOUSES);
    for (int house = 0; house < NUM_HOUSES; ++house)
    {
        const auto field = boost::trim_copy(scenario.getStringValue(houseNames[house], "Credits"));
        const int credits = scenarioNumber(field, 0, std::numeric_limits<int>::max(), DEFAULT_STARTINGCREDITS);
        AddPlayer(static_cast<HOUSETYPE>(house), computerOpponents && house != localHouse,
                  house == localHouse ? 1 : 2, credits);
    }

    for (const std::string section : {"UNITS", "STRUCTURES"})
    {
        const bool units = section == "UNITS";
        auto entries = scenario.KeyList_Open(section);
        while (!scenario.KeyList_EOF(entries))
        {
            const std::string key = scenario.KeyList_GetNextKey(&entries);
            std::istringstream entry(scenario.getStringValue(section, key));
            const std::string houseName = scenarioField(entry);
            const std::string item = scenarioField(entry);
            std::string health, position;
            const bool terrain = !units && key.compare(0, 3, "GEN") == 0;
            if (terrain)
                position = key.substr(3);
            else
            {
                health = scenarioField(entry);
                position = scenarioField(entry);
            }

            const int tile = scenarioNumber(position, 0, scenarioWidth * scenarioWidth - 1, -1);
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
                if (item == "Concrete")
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

void GameMan::Update(float dt, bool advanceBattle)
{
    if (m_campaignMission && advanceBattle)
        m_elapsed += dt;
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
