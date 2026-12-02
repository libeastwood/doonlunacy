#include <algorithm>
#include <cmath>
#include <limits>

#include "objects/WeaponClass.h"
#include "GameMan.h"
#include "Gfx.h"
#include "Log.h"
#include "MapClass.h"
#include "mmath.h"


WeaponClass::WeaponClass(const PlayerClass& newOwner, const std::string& weaponName, uint32_t attribute) :
    ObjectClass(newOwner, weaponName, attribute | OBJECT_WEAPON)
{
    clearStatus();

    try {
	m_damage = python::extract<int>(m_pyObject.attr("damage"));
	m_damagePiercing = python::extract<int>(m_pyObject.attr("damagePiercing"));
	m_damageRadius =  python::extract<int>(m_pyObject.attr("damageRadius"));
	m_inaccuracy = python::extract<int>(m_pyObject.attr("inaccuracy"));
	m_range = python::extract<int>(m_pyObject.attr("range"));
	m_reloadTime = python::extract<int>(m_pyObject.attr("reloadTime"));
	if(!python::extract<bool>(m_pyObject.attr("groundBlocked")))
	    setAttribute(OBJECT_AIRUNIT);
    }
    catch(python::error_already_set const &)
    {
	LOG(LV_FATAL, m_objectType, "Error loading object: %s", getObjectName().c_str());
	PyErr_Print();
	exit(EXIT_FAILURE);
    }

    const int baseReload = std::max(1, std::min(m_reloadTime, std::numeric_limits<int>::max() / 2));
    // A weapon keeps its sampled interval and starts at a separate phase.
    m_reloadTime = baseReload + getRandom(-baseReload / 4, baseReload / 2);
    m_reloadTimer = getRandom(1, std::max(1, m_reloadTime / 2));
}

bool WeaponClass::setDestination(ConstSPoint realDestination, uint32_t status)
{
    if (!m_shooter)
        return false;

    const MapClass* map = GameMan::Instance()->GetMap();
    const int spread = std::max<int>(0, m_inaccuracy);
    const SPoint scattered = realDestination + SPoint(getRandom(-spread, spread), getRandom(-spread, spread));
    const SPoint target(std::max<int>(0, std::min<int>(scattered.x, map->w * BLOCKSIZE - 1)),
                        std::max<int>(0, std::min<int>(scattered.y, map->h * BLOCKSIZE - 1)));
    if (!ObjectClass::setDestination(target, status))
        return false;

    const SPoint source = m_shooter->getCombatPosition();
    m_realPosition = source;
    Rect::setPosition(source / BLOCKSIZE);
    const int frameSize = m_graphic->getSize().y;
    setSize(UPoint(frameSize, frameSize));

    const PointFloat travel = PointFloat(target) - m_realPosition;
    const float length = travel.distance(PointFloat());
    if (length > 0)
    {
        m_direction = travel / length;
        const float angle = std::atan2(travel.y, travel.x) * (180.0f / M_PI);
        m_drawnAngle = static_cast<int>(m_numFrames * (angle < 0 ? angle + 360 : angle) / 360);
    }
    return true;
}

float WeaponClass::travelHeading() const
{
    return std::atan2(m_direction.y,m_direction.x);
}

float WeaponClass::flightHeight() const
{
    constexpr float muzzleHeight = .34f;
    return muzzleHeight + (m_shooter && m_shooter->hasAttribute(OBJECT_AIRUNIT) ? AircraftHeightInTiles : 0.f);
}

int WeaponClass::getImpactRadius() const
{
    return std::max({0, static_cast<int>(m_damageRadius), (m_explosionSize - 1) * BLOCKSIZE / 2});
}

void WeaponClass::dealDamage(const ObjectPtr& object, SPoint impact)
{
    if (!object || object == m_shooter || object->getStatus(STATUS_DESTROYED) ||
        !object->hasAttribute(OBJECT_UNIT | OBJECT_STRUCTURE))
        return;

    const Rect bounds = object->getCombatBounds();
    const SPoint nearest(std::max<int>(bounds.x, std::min<int>(impact.x, bounds.x + bounds.w - 1)),
                         std::max<int>(bounds.y, std::min<int>(impact.y, bounds.y + bounds.h - 1)));
    const float distance = impact.distance(nearest);
    const int radius = getImpactRadius();
    if (distance > radius)
        return;

    const float falloff = 1.0f - distance / (radius + 1);
    const int damage = static_cast<int>((m_damage + m_damagePiercing) * falloff) - object->getArmor();
    if (damage > 0)
        object->handleDamage(std::min<int>(damage, std::numeric_limits<int16_t>::max()), m_shooter);
}

void WeaponClass::update(float dt)
{
    ObjectClass::update(dt);
    if (getStatus(STATUS_DESTROYED))
        return;

    MapClass* map = GameMan::Instance()->GetMap();
    const PointFloat target(m_realDestination);
    const float remaining = m_realPosition.distance(target);
    const float travel = std::max(0.0f, m_maxSpeed * m_adjust);
    const float distance = std::min(remaining, travel);

    if (!hasAttribute(OBJECT_AIRUNIT))
    {
        // Sample the flight in pixel steps so a long frame cannot skip a wall.
        const int samples = static_cast<int>(std::ceil(distance));
        SPoint lastTile = getPosition();
        for (int step = 1; step <= samples; ++step)
        {
            const SPoint point(m_realPosition + m_direction * (distance * step / samples));
            const SPoint tile = point / BLOCKSIZE;
            if (tile == lastTile)
                continue;

            lastTile = tile;
            const ObjectPtr obstruction = map->getCell(tile)->getGroundObject();
            if (obstruction && obstruction != m_shooter &&
                obstruction->hasAttribute(OBJECT_STRUCTURE) && !obstruction->getStatus(STATUS_DESTROYED))
            {
                m_realPosition = point;
                Rect::setPosition(tile);
                destroy();
                return;
            }
        }
    }

    m_realPosition = distance == remaining ? target : m_realPosition + m_direction * distance;
    Rect::setPosition(SPoint(m_realPosition) / BLOCKSIZE);
    if (distance == remaining || m_maxSpeed <= 0)
        destroy();
}

bool WeaponClass::destroy()
{
    if (!ObjectClass::destroy())
        return false;

    GameMan::Instance()->GetMap()->damage(this, m_realPosition);
    return true;
}
