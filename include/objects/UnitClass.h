#ifndef DUNE_OBJECTS_UNITCLASS_H
#define DUNE_OBJECTS_UNITCLASS_H

#include <list>
#include <optional>
#include <string>

#include "objects/ObjectClass.h"
#include "PlayerClass.h"
#include "TerrainClass.h"

typedef std::list <UPoint> Path;
//! Base class for all units
class UnitClass : public ObjectClass
{
  public:
    //! @name Constructor and destructor
    //@{
    UnitClass(const PlayerClass& newOwner, const std::string& unitName, uint32_t attribute = 0);
    //@}

    virtual bool canPass(UPoint pos);
    //! Function used e.g. by air units to calculate their posision, etc.
    virtual void checkPos() = 0;
    
    virtual void draw(Image& dest, SPoint off, SPoint view);
    
    virtual bool destroy();
    virtual void deploy(SPoint newPosition);
   	
    void setAngle(int newAngle);
    bool canPilot() const;
    bool hasLoadedWeapon() const;
    virtual void beginPilot();
    virtual void endPilot();
    void pilotInput(float heading, int throttle, bool trigger);

    virtual void update(float dt);
    virtual bool setDestination(ConstSPoint realDestination, uint32_t status = 0);
    void setFormationDestination(SPoint tile, float pace);
    bool orderAttack(const ObjectPtr& target);
    virtual void stop();
    virtual void setPosition(SPoint pos);
    virtual inline void setStatus(uint32_t status) {
    	ObjectClass::setStatus(status);
    	if(status & STATUS_SELECTED && getStatus(STATUS_CONTROLLABLE))
    	    playSelectSound();
    }

    void playConfirmSound();
    void playSelectSound();
        
  protected:
	bool AStarSearch();
	
	
	//! That's where the actual move of unit takes place
   	virtual void move();
    //! Find next spot to which to move unit and set all neede variables
	virtual void navigate();

    virtual void setSpeeds();
    virtual void turn();
   	void turnLeft();
	void turnRight();

	bool targeting();
	void setGuardPoint(UPoint newGuardPoint);

    struct Pilot {
        SPoint previousDestination;
        uint32_t previousOrder;
        std::weak_ptr<ObjectClass> target;
        bool hadRoute;
        bool trackingTarget;
        float heading;
        int throttle = 0;
        bool trigger = false;
    };
    std::optional<Pilot> m_pilot;
    void updatePilot();

    float   m_speedCap;

    int16_t m_baseID,
	   m_destAngle,
	   m_deviationTimer,
	   m_nextSpotAngle,
	   m_noCloserPointCount;

    SPoint  m_nextSpot,
            m_guardPoint;        

    int m_findTargetTimer = 0;
    bool m_trackingTarget = false;
    Path m_pathList;
    std::vector<SoundPtr> m_confirmSound,
			  m_selectSound;
};

#endif // DUNE_OBJECTS_UNITCLASS_H
