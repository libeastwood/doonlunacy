#ifndef DUNE_TERRAINCLASS_H
#define DUNE_TERRAINCLASS_H

#include <array>
#include <set>

#include "DataCache.h"
#include "Definitions.h"
#include "mmath.h"
#include "objects/ObjectClass.h"

#include <list>

#define DAMAGEPERCELL 5
#define FOGTIMEOUT 10

typedef struct
{
    uint32_t damageType;
    int	tile;
    UPoint realPos;
} DAMAGETYPE;


class TerrainClass  : public UPoint
{
    public:
	TerrainClass();
	~TerrainClass();

	void draw(Image& dest, SPoint pos);

/*	void assignAirUnit(uint32_t newObjectID);
	void assignDeadObject(uint32_t newObjectID);
	void assignNonInfantryGroundObject(uint32_t newObjectID);
	void assignUndergroundUnit(uint32_t newObjectID);*/
	void assignObject(uint32_t newObjectID);

	/*
	void unassignAirUnit(uint32_t ObjectID);
	void unassignDeadObject(uint32_t ObjectID);
	void unassignNonInfantryGroundObject(uint32_t ObjectID);
	*/
	bool unassignObject(uint32_t ObjectID);
	/*
	void unassignInfantry(uint32_t ObjectID, int currentPosition);
	void unassignUndergroundUnit(uint32_t ObjectID);
	*/

#if 0
	/*!
	 * returns a pointer to an air unit in current cell (if there's one)
	 * @return ObjectClass* pointer to air unit
	 */
	ObjectClass* getAirUnit();

	/*!
	 * returns a pointer to a dead object in current cell (if there's one)
	 * @return ObjectClass*  pointer to dead object
	 */
	ObjectClass* getDeadObject();

	/*!
	 * returns a pointer to a non infantry ground object in current cell (if there's one)
	 * @return ObjectClass*  pointer to non infantry ground object
	 */
	ObjectClass* getNonInfantryGroundObject();

	/*!
	 * returns a pointer to an underground object in current cell (if there's one)
	 * @return ObjectClass*  pointer to underground object(sandworm?)
	 */
	ObjectClass* getUndergroundUnit();
#endif
	/*!
	 * returns a pointer to an ground object in current cell (if there's one)
	 * @return ObjectClass*  pointer to ground object
	 */
	ObjectPtr getGroundObject();
	bool hasAirUnit() const;
	bool allowsUnit(bool airborne);

	/*!
	 * returns a pointer to infantry object in current cell (if there's one)
	 * @return ObjectClass*  pointer to infantry object
	 */
	/*
	ObjectClass* getInfantry();
	//ObjectClass* getInfantry(int i);*/
	ObjectPtr getObject();
	ObjectPtr getObjectAt(UPoint pos);
	ObjectPtr getObjectWithID(uint32_t objectID);

	inline bool hasAnObject() { return !m_assignedObjects.empty(); }

	//!@{
	//! @name setters and getters
	/*
	inline bool hasADeadObject() { return !m_assignedDeadObjects.empty(); }
	*/
	inline bool hasAGroundObject() { return (getGroundObject() != NULL); }
	/*
	inline bool hasAnAirUnit() { return !m_assignedAirUnits.empty(); }
	inline bool hasAnUndergroundUnit() { return !m_assignedUndergroundUnits.empty(); }
	inline bool hasANonInfantryGroundObject() { return !m_assignedNonInfantryGroundObjects.empty(); }
	inline bool hasInfantry() { return !m_assignedInfantry.empty(); }
	*/
	bool hasSpice() const { return m_spice > 0; }
        int harvestSpice(int amount);
        unsigned char roadTraffic = 0;
        int roadOwner() const { return m_roadOwner; }
        void setRoadOwner(int house) { m_roadOwner = house; }

	inline int getTile() { return m_tile; }
	inline void setTile(int newTile) { m_tile = newTile; }

	inline int getType() { return m_type; }
	void setType(int newType);

	bool isMountain() { return  (m_type == Terrain_Mountain); }

	inline bool isRock() { return ((m_type == Terrain_Rock) || (m_type == Structure_Slab1) 
		|| (m_type == Terrain_Mountain)); }
	inline bool isSand() { return ((m_type == Terrain_Dunes) || (m_type == Terrain_Sand)); }
	inline bool isBloom() { return ((m_type == Terrain_Sand) && ((m_tile == Terrain_a2) 
		    || (m_tile == Terrain_a3))); }
	inline bool isSpice() { return ((m_type == Terrain_Spice) || (m_type == Terrain_ThickSpice)); }
	inline bool isThickSpice() { return (m_type == Terrain_ThickSpice); }

	bool isNextToHidden() const;
	inline bool isNextToFogged() { return (m_fogTile != Terrain_HiddenFull); }

	inline int getSandRegion() { return m_sandRegion; }
	inline int getDamageType() { return m_damageType; }
	inline void setSandRegion(int newSandRegion) { m_sandRegion = newSandRegion; }

	float getDifficulty() { return m_difficulty; }

	inline bool isExplored(int player) 	{return m_explored[player];}
	inline void setExplored(int player, bool truth) { //if(truth)
	    //m_lastAccess[player] = clock();
	    m_explored[player] = truth; 
	}

	bool isFogged(int player);
	inline void setOwner(int newOwner) { m_owner = newOwner; }
	inline int getOwner() { return m_owner; }

	void setHideTile(int team, int newTile) { m_hideTiles.at(team) = newTile; }

	inline void setFogTile(int newTile) { m_fogTile = newTile; }
	//@}

	void clearDamage();
	/*!
	 *  Inflict damage to all objects assigned to given cell and change
	 *  tile to a damaged one.
	 *  @param damager pointer to object that causes damage
	 *  @param damagerOwner pointer to owner of the damager
	 *  @param realPos bullets always have realPos as they are not assigned to any cells
	 *  @param bulletType can be bullet, rocket, deviator rocket, large rocket, etc.
	 *  @param bulletDamage how deadly a given bullet is
	 *  @param damagePiercing additional damage caused by byllet
	 *  @param damageRadius bullets affect only one cell, rockets can have bigger radius of destruction
	 *  @param air the bullet is aimed at an air unit
	 */
	void damageCell(WeaponClass* weapon, SPoint impact, std::set<uint32_t>& hitObjects);

    private:
        int m_roadOwner = -1;

	bool	m_explored[MAX_PLAYERS];

	clock_t	*m_lastAccess;

	//! How difficult it is to move in this cell
	float m_difficulty;

	      //! How much spice on this particular cell is left
	        int m_spice;

	std::array<int, MAX_PLAYERS + 1> m_hideTiles;
	int	m_fogTile,
		//! Remember last colour(radar)
		m_fogColour,
		m_owner,
		m_sandRegion,
		m_type;
	/*!
	 * tile assigned to current cell
	 * @note need pretile because when smoothing random map, you need to know what all the tiles are before smoothed
	 */
	int m_tile;		

	ImagePtr m_img;
	ImagePtr m_hiddenImg;

	ObjectMap m_assignedObjects;

	//! damage positions
	DAMAGETYPE	m_damage[DAMAGEPERCELL];
	uint32_t m_damageType;
	int	m_damagePos;
};

#endif // DUNE_TERRAINCLASS_H

