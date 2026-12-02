#ifndef DUNE_GAMEMANAGER_H
#define DUNE_GAMEMANAGER_H

#include <map>
#include <optional>

#include "Campaign.h"
#include "CityForces.h"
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
                      bool computerOpponents = false, int mission = 0, bool city = false,
                      CityDifficulty difficulty = CityDifficulty::Easiest, bool secondHuman = false);
    bool isCityGame() const { return !m_city.is_none(); }
    std::string cityCaption(int page = 0) const;
    std::string cityBriefing, cityVictory, cityDefeat;
    SkirmishOutcome cityMissionOutcome() const;
    void addCityRoad(SPoint tile, int house);
    bool isLocalCityMCV(const ObjectPtr& unit) const;
    bool deployCityMCV(const ObjectPtr& unit);
    struct District {
        int land, pollution, crime, powered, density;
    };
    const std::map<uint32_t, District>& districts() const { return m_districts; }
    void changeCityTax(int delta);
    void recordCityDamage(const ObjectClass& target, const ObjectPtr& attacker, int damage, bool lost);
    const CityForces& cityForces(HOUSETYPE house) const { return m_cityForces.at(house); }
    void changePoliceFunding(int delta);
    int policeFunding() const;
    bool cityHasPower(int house) const;
    bool cityPlanePurchase() const { return m_cityPlanePurchase; }
    void setCityPlanePurchase(bool enabled) { m_cityPlanePurchase = enabled; }
    bool cityPlaneFreePerAirport() const { return m_cityPlaneFreePerAirport; }
    void setCityPlaneFreePerAirport(bool enabled) { m_cityPlaneFreePerAirport = enabled; }
    bool cityPlaneBuildTime() const { return m_cityPlaneBuildTime; }
    void setCityPlaneBuildTime(bool enabled) { m_cityPlaneBuildTime = enabled; }
    SkirmishOutcome getSkirmishOutcome() const;
    SkirmishOutcome getCampaignOutcome() const;
    int cityTechLevel() const { return m_cityTech; }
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
    class PlayerView {
    public:
        PlayerView(GameMan& game, HOUSETYPE house) : game(game), previous(game.m_localHouse) { game.m_localHouse = house; }
        ~PlayerView() { game.m_localHouse = previous; }
        PlayerView(const PlayerView&) = delete;
    private:
        GameMan& game;
        HOUSETYPE previous;
    };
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
    void updateCity(float dt);
    struct Breach { int seconds, x, y, width, height, worms; };
    std::optional<Breach> m_breach;
    std::string m_breachText;
    float m_noticeUntil = 0;
    float m_firstRaid = 0;
    float m_nextCityAI = 0;
    std::unique_ptr<PlayerClass> m_natives;
    void updateCityEvents();
    void initCityForces(uint32_t seed);
    void updateCityOpponents();
    std::array<CityForces, NUM_HOUSES> m_cityForces{};
    std::map<std::string, int> m_cityPrices;
    std::map<uint32_t, District> m_districts;
    std::vector<SPoint> m_cityRoads;
    python::object m_city;
    int m_cityTech = 8;
    bool m_cityPlanePurchase = true;
    bool m_cityPlaneFreePerAirport = true;
    bool m_cityPlaneBuildTime = true;
    double m_cityClock = 0;
    double m_cityDayLength = 2.5;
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

