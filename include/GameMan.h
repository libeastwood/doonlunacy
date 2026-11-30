#ifndef DUNE_GAMEMANAGER_H
#define DUNE_GAMEMANAGER_H

#include <map>

#include "Campaign.h"
#include "MapGenerator.h"
#include "MapClass.h"
#include "PlayerClass.h"
#include "singleton.h"
#include "houses.h"

#include "objects/StructureClass.h"
#include "objects/UnitClass.h"
#include "objects/WeaponClass.h"

//! @note GameMan pronounced G-Man http://en.wikipedia.org/wiki/G-Man_%28Half-Life%29

extern uint8_t lookDist[11];


class GameMan : public Singleton<GameMan>
{
  friend class Singleton<GameMan>;
  friend class MapClass;
  friend class MapGenerator;

  public:
    GameMan();
    ~GameMan();
    
    void Init();
    void Clear();
    bool LoadScenario(std::string scenarioName, HOUSETYPE localHouse = HOUSE_ATREIDES,
                      bool computerOpponents = false, int mission = 0);
    SkirmishOutcome getSkirmishOutcome() const;
    SkirmishOutcome getCampaignOutcome() const;
    int getCampaignMission() const { return m_campaignMission; }
    const CampaignObjective& campaignObjective() const { return m_objective; }
    
    void AddPlayer(HOUSETYPE House, bool ai, int team, int credits = DEFAULT_STARTINGCREDITS);
    ObjectPtr createObject(std::string itemName, const PlayerClass& Owner);

    /*!
     *  As the name suggests it saves current map to a BMP file.
     *  Currently only terrain without units, buildings, etc.
     *  @param filename of file to which mapshot should be saved. By default: mapshot.bmp
     */

    void TakeMapScreenshot(std::string filename = "mapshot.bmp");
    
    MapClass * GetMap() const noexcept { return m_map; }
    const std::vector<PlayerClass>& GetPlayers() { return m_players; }
    inline bool playerExists(uint8_t i) { return i < m_players.size(); }
    PlayerClass& GetPlayer(int i) { return m_players[i]; }
    inline ObjectTypeMap::const_iterator getObjectsBegin() { return m_objects.begin(); }
    inline ObjectTypeMap::const_iterator getObjectsEnd() { return m_objects.end(); }
    ObjectPtr getObject(uint32_t objectID);
    uint32_t addObject(ObjectPtr object);
    void removeObject(uint32_t objectID);
    SPoint getTacticalPos() { return m_tacticalPos; }
    PlayerClass& LocalPlayer() { return m_players[m_localHouse]; }
    const PlayerClass& LocalPlayer() const { return m_players[m_localHouse]; }
    void Update(float dt, bool advanceBattle = true);
    //FIXME: This shouldn't be here
    bool placingMode;

    //void Select(List* objectList);
    //void Unselect(List* objectList);
  protected:

    struct Reinforcement {
        HOUSETYPE house;
        std::string unit;
        bool enemyBase;
        float due;
        float repeat;
    };
    void updateCampaignSupport();
    bool deployReinforcement(const Reinforcement& wave);
    std::vector<Reinforcement> m_reinforcements;
    float m_nextHarvesterCheck = 0;
    MapClass *m_map = nullptr;
    HOUSETYPE m_localHouse = HOUSE_ATREIDES;
    int m_campaignMission = 0;
    CampaignObjective m_objective;
    float m_elapsed = 0;
    bool m_localStartedWithUnits = false;
    std::vector<PlayerClass> m_players;
    ObjectTypeMap m_objects;
    uint32_t m_objectIDCounter;
    SPoint m_tacticalPos;
};

#endif // DUNE_GAMEMANAGER_H

