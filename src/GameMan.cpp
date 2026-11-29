#include "Definitions.h"
#include <eastwood/IniFile.h>
#include <eastwood/IStream.h>

#include "GameMan.h"
#include "Gfx.h"
#include "ResMan.h"
#include "PythonObjects.h"

#include "objects/BuilderClass.h"
#include "objects/StructureClass.h"
#include "objects/AirUnit.h"
#include "objects/GroundUnit.h"
#include "objects/InfantryClass.h"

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

void GameMan::AddPlayer(HOUSETYPE House, bool ai, int team)
{
    if (m_players.size() > (unsigned)House)
    {
	LOG(LV_ERROR, "GameMan" , "Trying to create already existing player!");
	exit(EXIT_FAILURE);
    }

    m_players.emplace_back(House, House, House, DEFAULT_STARTINGCREDITS, team, ai);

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
    else if(objectClass == "Structure")
	newObject.reset(new StructureClass(Owner, itemName));
    else
	LOG(LV_ERROR, "GameMan", "createObject: item %s, %s unknown type!", itemName.c_str(), objectClass.c_str());

    if (newObject)
        addObject(newObject);

    return newObject;
}

bool GameMan::LoadScenario(std::string scenarioName, HOUSETYPE localHouse, bool computerOpponents)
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
    m_tacticalPos = SPoint(tacticalPos % 64, tacticalPos / 64);
    m_map = MapGenerator::Instance()->createOldMap(fields, seed, blooms);
    m_localHouse = localHouse;
    m_players.reserve(NUM_HOUSES);
    for (int house = 0; house < NUM_HOUSES; ++house)
        AddPlayer(static_cast<HOUSETYPE>(house), computerOpponents && house != localHouse,
                  house == localHouse ? 1 : 2);

    eastwood::IniFile::KeyListHandle myListHandle;

    myListHandle = scenario.KeyList_Open("UNITS");

    while (!scenario.KeyList_EOF(myListHandle))
    {
	std::string tmpkey = scenario.KeyList_GetNextKey(&myListHandle);
	std::string tmp = scenario.getStringValue("UNITS", tmpkey);
	std::string HouseStr, UnitStr;
	int health, pos;
	sScanf(tmp, "%S,%S,%d,%d", &HouseStr, &UnitStr, &health, &pos);

	int house;

	if ((HouseStr == "Atreides") || (HouseStr == "ATREIDES"))
	    house = HOUSE_ATREIDES;
	else if ((HouseStr == "Ordos") || (HouseStr == "ORDOS"))
	    house = HOUSE_ORDOS;
	else if ((HouseStr == "Harkonnen") || (HouseStr == "HARKONNEN"))
	    house = HOUSE_HARKONNEN;
	else if ((HouseStr == "Fremen") || (HouseStr == "FREMEN"))
	    house = HOUSE_FREMEN;
	else if ((HouseStr == "Sardaukar") || (HouseStr == "SARDAUKAR"))
	    house = HOUSE_SARDAUKAR;
	else if ((HouseStr == "Mercenary") || (HouseStr == "MERCENARY"))
	    house = HOUSE_MERCENARY;
	else
	{
	    LOG(LV_WARNING, "GameMan", "LoadScenario: Invalid house string: %s", HouseStr.c_str());
	    house = HOUSE_ATREIDES;
	}

	if (pos <= 0)
	{
	    LOG(LV_WARNING, "GameMan", "LoadScenario: Invalid position string: %d", pos);
	    pos = 0;
	}

	ObjectPtr newUnit = m_players[house].placeUnit(UnitStr, UPoint(pos % 64, pos / 64));
	if (!newUnit)
	    LOG(LV_WARNING, "GameMan", "LoadScenario: This file is not a valid unit entry: %d. (invalid unit position)", pos);
    }

    scenario.KeyList_Close(&myListHandle);


    myListHandle = scenario.KeyList_Open("STRUCTURES");

    while (!scenario.KeyList_EOF(myListHandle))
    {
	std::string tmpkey = scenario.KeyList_GetNextKey(&myListHandle);
	std::string tmp = scenario.getStringValue("STRUCTURES", tmpkey);

	if (tmpkey.find("GEN") == 0)
	{
	    // Gen Object/Structure
	    std::string PosStr = tmpkey.substr(3, tmpkey.size() - 3);
	    int pos = atoi(PosStr.c_str());

	    std::string HouseStr, BuildingStr;
	    sScanf(tmp, "%S,%S", &HouseStr, &BuildingStr);

	    int house;

	    if ((HouseStr == "Atreides") || (HouseStr == "ATREIDES"))
		house = HOUSE_ATREIDES;
	    else if ((HouseStr == "Ordos") || (HouseStr == "ORDOS"))
		house = HOUSE_ORDOS;
	    else if ((HouseStr == "Harkonnen") || (HouseStr == "HARKONNEN"))
		house = HOUSE_HARKONNEN;
	    else if ((HouseStr == "Fremen") || (HouseStr == "FREMEN"))
		house = HOUSE_FREMEN;
	    else if ((HouseStr == "Sardaukar") || (HouseStr == "SARDAUKAR"))
		house = HOUSE_SARDAUKAR;
	    else if ((HouseStr == "Mercenary") || (HouseStr == "MERCENARY"))
		house = HOUSE_MERCENARY;
	    else
	    {
		LOG(LV_WARNING, "GameMan", "LoadScenario: Invalid house string: %s", HouseStr.c_str());
		house = HOUSE_ATREIDES;
	    }

	    /*
	    //FIXME: Fix this here and in addPlayer
	    if(m_players->size() > house) {
	    LOG(LV_ERROR, "MapGenerator","player[%d]== NULL",(int) house);
	    exit(EXIT_FAILURE);
	    }
	    */


	    //Using INVALID_POS instead of NONE to avoid warnings.
	    //FIXME: Maybe we should rename INVALID_POS to INVALID or sth
	    if (BuildingStr == "Concrete")
		m_players[house].placeStructure(INVALID_POS, INVALID_POS, "Slab1", UPoint(pos % 64, pos / 64));
	    else if (BuildingStr == "Wall")
		m_players[house].placeStructure(INVALID_POS, INVALID_POS, "Wall", UPoint(pos % 64, pos / 64));
	    else
		LOG(LV_WARNING, "GameMan", "LoadScenario: Invalid building string: %s", BuildingStr.c_str());
	}
	
	else
	{
	    // other structure
	    std::string HouseStr, BuildingStr;
	    int health, pos;
	    sScanf(tmp, "%S,%S,%d,%d", &HouseStr, &BuildingStr, &health, &pos);

	    int house;

	    if ((HouseStr == "Atreides") || (HouseStr == "ATREIDES"))
		house = HOUSE_ATREIDES;
	    else if ((HouseStr == "Ordos") || (HouseStr == "ORDOS"))
		house = HOUSE_ORDOS;
	    else if ((HouseStr == "Harkonnen") || (HouseStr == "HARKONNEN"))
		house = HOUSE_HARKONNEN;
	    else if ((HouseStr == "Fremen") || (HouseStr == "FREMEN"))
		house = HOUSE_FREMEN;
	    else if ((HouseStr == "Sardaukar") || (HouseStr == "SARDAUKAR"))
		house = HOUSE_SARDAUKAR;
	    else if ((HouseStr == "Mercenary") || (HouseStr == "MERCENARY"))
		house = HOUSE_MERCENARY;
	    else
	    {
		LOG(LV_WARNING, "GameMan", "LoadScenario: Invalid house string: %s", HouseStr.c_str());
		house = HOUSE_ATREIDES;
	    }

	    //Using INVALID_POS instead of NONE to avoid warnings.
	    //FIXME: Maybe we should rename INVALID_POS to INVALID or sth
	    ObjectPtr newStructure = m_players[house].placeStructure(INVALID_POS, INVALID_POS, BuildingStr, UPoint(pos % 64, pos / 64));

	    if (newStructure == NULL)
		LOG(LV_WARNING, "GameMan", "LoadScenario: Invalid position: %d", pos);
	}
    }

    scenario.KeyList_Close(&myListHandle);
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
    bool localSurvives = false;
    bool opponentSurvives = false;
    for (const auto& group : m_objects)
    {
        if (!(group.first & (OBJECT_UNIT | OBJECT_STRUCTURE)))
            continue;

        for (const auto& entry : group.second)
        {
            const ObjectPtr& object = entry.second;
            if (object->getStatus(STATUS_DESTROYED))
                continue;
            if (object->getOwner().getTeam() == localTeam)
                localSurvives = true;
            else
                opponentSurvives = true;
            if (localSurvives && opponentSurvives)
                return SkirmishOutcome::Ongoing;
        }
    }
    if (localSurvives)
        return SkirmishOutcome::Victory;
    if (opponentSurvives)
        return SkirmishOutcome::Defeat;
    return SkirmishOutcome::Draw;
}

void GameMan::Update(float dt, bool advanceBattle)
{
    // Projectiles created during an update start ticking on the next frame.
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
