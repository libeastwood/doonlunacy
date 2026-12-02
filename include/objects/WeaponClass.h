#ifndef DUNE_OBJECTS_WEAPONCLASS_H
#define DUNE_OBJECTS_WEAPONCLASS_H

#include "objects/ObjectClass.h"
#include "PlayerClass.h"

class WeaponClass : public ObjectClass
{
    public:
	WeaponClass(const PlayerClass& newOwner, const std::string& weaponName, uint32_t attribute = 0);
	inline void setShooter(ObjectPtr shooter) { m_shooter = shooter; }
	virtual void update(float dt);
	virtual bool destroy();
	virtual bool setDestination(ConstSPoint realDestination, uint32_t status = 0);
        int16_t getRange() const { return m_range; }
        int getImpactRadius() const;
        float travelHeading() const;
        float flightHeight() const;
        void tickReload() { if (m_reloadTimer > 0) --m_reloadTimer; }
        bool loaded() const { return m_reloadTimer == 0; }
        void beginReload() { m_reloadTimer = m_reloadTime; }

        void dealDamage(const ObjectPtr& object, SPoint impact);

    private:
        int16_t m_damage,
                m_damagePiercing,
                m_damageRadius,
                m_inaccuracy,
                m_range;
        int m_reloadTime;
        int m_reloadTimer = 0;

        PointFloat m_direction;

	ObjectPtr m_shooter;


}; 

#endif // DUNE_OBJECTS_WEAPONCLASS_H
