#include <math.h>
#include <algorithm>
#include "objects/WeaponClass.h"
#include <limits>
#include <queue>
#include <tuple>

#include "Definitions.h"
#include "GameData.h"
#include "GameMan.h"
#include "Gfx.h"
#include "Log.h"
#include "MapClass.h"
#include "Settings.h"
#include "SoundPlayer.h"
#include "PythonObjects.h"

#include "objects/ObjectClass.h"
#include "objects/UnitClass.h"

UnitClass::UnitClass(const PlayerClass& newOwner, const std::string& unitName, uint32_t attribute) : ObjectClass(newOwner, unitName, attribute | OBJECT_UNIT)
{
    m_attackMode = DEFENSIVE;

    try {
	std::vector<python::object> soundStrings = getPyObjectVector<python::object>(m_pyObject.attr("confirmSound"));
	m_confirmSound.resize(soundStrings.size());
	for(size_t i = 0; i < soundStrings.size(); i++)
	    m_confirmSound[i] = DataCache::Instance()->getGameData(getPyObjectType(soundStrings[i], 0))->getSound();
	soundStrings = getPyObjectVector<python::object>(m_pyObject.attr("selectSound"));
	m_selectSound.resize(soundStrings.size());
	for(size_t i = 0; i < soundStrings.size(); i++)
	    m_selectSound[i] = DataCache::Instance()->getGameData(getPyObjectType(soundStrings[i], 0))->getSound();
    }
    catch(python::error_already_set const &)
    {
	LOG(LV_FATAL, m_objectType, "Error loading object: %s", getObjectName().c_str());
	PyErr_Print();
	exit(EXIT_FAILURE);
    }

    m_speedCap = NONE;


    m_destination = SPoint(INVALID_POS, INVALID_POS);
    m_guardPoint = SPoint(INVALID_POS, INVALID_POS);
    m_nextSpot = SPoint(INVALID_POS, INVALID_POS);
    setAngle(LEFT);
    setStatus(STATUS_ACTIVE | STATUS_RESPONDABLE);
}

bool UnitClass::canPass(UPoint pos)
{
    MapClass * map = m_owner->getMap();

    return (map->cellExists(pos) && !map->getCell(pos)->hasAGroundObject() && !map->getCell(pos)->isMountain());
}

/*virtual*/
void UnitClass::deploy(SPoint newPosition)
{
    MapClass* map = m_owner->getMap();
    
    if (map->cellExists(newPosition))
    {
	setPosition(newPosition);

	if (m_guardPoint == SPoint(INVALID_POS, INVALID_POS))
	    m_guardPoint = getPosition();

	setDestination(m_guardPoint*BLOCKSIZE);

	//  clearStatus(STATUS_PICKEDUP);

	setStatus(STATUS_RESPONDABLE | STATUS_ACTIVE);

	setVisible(true);

	//FIXME: This decreases cpu consumption by about 30%-40%, but causes problems if fog of war is enabled.
	//       Need to think of sth more effective.
	map->viewMap(m_owner->getTeam(), getPosition(), getViewRange() );

    }

}

bool UnitClass::destroy()
{
    if (ObjectClass::destroy())
    {
	LOG(LV_INFO, m_objectType, "Destroying %S... ", &((ConstString)*this));
	m_target.reset();
	//gman->GetObjectTree()->RemoveObject(getObjectID());

	//m_owner->decrementUnits(getObjectName());

	clearStatus(STATUS_RESPONDABLE);
	/*
	   imageW = graphic->w / numDeathFrames;
	   imageH = graphic->h;
	   xOffset = (imageW - BLOCKSIZE) / 2;    //this is where it actually draws the graphic
	   yOffset = (imageH - BLOCKSIZE) / 2;    //cause it draws at top left, not middle
	   */
	//m_frameTimer = m_frameTime;
	//m_deathFrame = 0;

	//if (isVisible(getOwner()->getTeam()))
	//    PlayDestroySound();

	//gman->GetUnits()->remove(this);

	//delete this;

	//if (map->cellExists(&location))
	// map->getCell(&location)->assignDeadObject(this);
	return true;
    }
    return false;
}


/*virtual*/
void UnitClass::draw(Image& dest, SPoint off, SPoint view)
{
    ObjectClass::draw(dest, off, view);

    // Show path on the screen
#if 1

    if (getStatus(STATUS_SELECTED) && !m_pathList.empty())
    {
	for(Path::const_iterator iter = m_pathList.begin(); iter != m_pathList.end(); iter++)
	{
	    UPoint pos(off + (*iter) * BLOCKSIZE - view * BLOCKSIZE + BLOCKSIZE / 2);
	    Rect rect(pos.x, pos.y, 2, 2);
	    dest.drawRect(rect, houseColour[m_owner->getColour()]);
	}
    }
#endif

}

/*virtual*/
void UnitClass::move()
{
    if (getStatus(STATUS_MOVING))
    {
        const PointFloat destination = PointFloat(m_nextSpot) * BLOCKSIZE + BLOCKSIZE / 2;
        PointFloat step = m_speed * m_adjust;
        if (getStatus(STATUS_BADLYDAMAGED) && !hasAttribute(OBJECT_AIRUNIT))
            step /= 2;

        m_realPosition += step;

        const PointFloat origin = PointFloat(getPosition()) * BLOCKSIZE + BLOCKSIZE / 2;
        if (origin.distance(m_realPosition) >= origin.distance(destination) / 2)
            unassignFromMap(getPosition());

        if ((m_realPosition.x - destination.x) * step.x +
            (m_realPosition.y - destination.y) * step.y >= 0 &&
            (step.x != 0 || step.y != 0))
        {
            m_realPosition = destination;
            Rect::setPosition(m_nextSpot);
            if (getPosition() == m_destination)
                setStatus(STATUS_FORCED);
            clearStatus(STATUS_MOVING);
            setStatus(STATUS_JUSTSTOPPEDMOVING);
            m_owner->getMap()->viewMap(m_owner->getTeam(), getPosition(), getViewRange());
        }
    }
    else
        clearStatus(STATUS_JUSTSTOPPEDMOVING);

    checkPos();
}

/*virtual*/
void UnitClass::navigate()
{
    if (!getStatus(STATUS_MOVING))
    {
        if (getPosition() != m_destination)
        {
            if (!getStatus(STATUS_NEXTSPOTFOUND))
            {
                if (m_nextSpotAngle == m_drawnAngle)
                {
                    if (m_pathList.empty() && (m_checkTimer == 0))
                    {
                        m_checkTimer = 100;

                        if (!AStarSearch() && !getStatus(STATUS_ATTACKING) &&
                            ++m_noCloserPointCount >= 3)
                        { //try searching for a path a number of times then give up
/*                            if (m_target && m_targetFriendly
                                    && (m_target->getObjectName() != "Repair Yard")
                                    && ((m_target->getObjectName() != "Refinery")
                                        || (getObjectName() != "Harvester")))
                            {

                                setTarget();
                            }
*/
                            setDestination(getRealPosition()); //can't get any closer, give up

                            clearStatus(STATUS_FORCED);
                            m_speedCap = NONE;
                        }
                    }

                    if (!m_pathList.empty())
                    {
                        m_nextSpot = m_pathList.front();
                        m_pathList.pop_front();
                        setStatus(STATUS_NEXTSPOTFOUND);
                        m_checkTimer = 0;
                        m_noCloserPointCount = 0;
                    }
                }
            }

            else
            {
                int tempAngle;

                if ((tempAngle = m_owner->getMap()->getPosAngle(getPosition(), m_nextSpot)) != -1)
                    m_nextSpotAngle = tempAngle;

                if (!canPass(m_nextSpot))
                {
                    clearStatus(STATUS_NEXTSPOTFOUND);
                    m_pathList.clear();
                }

                else if (m_drawnAngle == m_nextSpotAngle)
                {
		    setStatus(STATUS_MOVING);
                    clearStatus(STATUS_NEXTSPOTFOUND);
                    assignToMap(m_nextSpot);
                    m_angle = m_drawnAngle;
                    setSpeeds();

                }
            }
        }

        else if (!getStatus(STATUS_ATTACKING)) // Random idle turning.
        {
            if (getRandom<uint16_t>(0, RANDOMTURNTIMER) == 0)
                m_nextSpotAngle = getRandom<uint8_t>(0, 7); //choose a random one of the eight possible angles
        }
    }
}

void UnitClass::setAngle(int newAngle)
{
    if (!getStatus(STATUS_MOVING) && (newAngle >= 0) && (newAngle < NUM_ANGLES))
    {
        m_angle = m_drawnAngle = newAngle;
        m_nextSpotAngle = m_drawnAngle;
        clearStatus(STATUS_NEXTSPOTFOUND);
    }
}


void UnitClass::playConfirmSound() {
    if(!m_confirmSound.empty())
        SoundPlayer::Instance()->playSound(m_confirmSound[cosmeticRandom(0,m_confirmSound.size()-1)]);
}

void UnitClass::playSelectSound() {
    if(!m_selectSound.empty())
        SoundPlayer::Instance()->playSound(m_selectSound[cosmeticRandom(0,m_selectSound.size()-1)]);
}
/*virtual*/
bool UnitClass::setDestination(ConstSPoint realDestination, uint32_t status)
{
    if ((status & STATUS_ATTACKING) && m_weapons.empty())
        return false;

    const bool moving = getStatus(STATUS_MOVING);
    if (!ObjectClass::setDestination(realDestination, status))
        return false;

    m_speedCap = NONE;
    m_trackingTarget = false;
    m_pathList.clear();
    m_checkTimer = 0;
    m_noCloserPointCount = 0;
    if (moving)
        setStatus(STATUS_MOVING);
    else
        clearStatus(STATUS_NEXTSPOTFOUND);

    if (m_guardPoint != m_destination && getStatus(STATUS_CONTROLLABLE) && status != STATUS_NONE)
        playConfirmSound();

    return true;
}

void UnitClass::setFormationDestination(SPoint tile, float pace)
{
    if (setDestination(tile * BLOCKSIZE + BLOCKSIZE / 2, STATUS_DEFAULT))
        m_speedCap = pace;
}

void UnitClass::setGuardPoint(UPoint newGuardPoint)
{
    MapClass* map = m_owner->getMap();

    if (map->cellExists(newGuardPoint) || (newGuardPoint == UPoint(INVALID_POS, INVALID_POS)))
	m_guardPoint = newGuardPoint;
}

void UnitClass::setPosition(SPoint pos)
{
    ObjectClass::setPosition(pos);
    if (m_owner->getMap()->cellExists(pos))
        m_realPosition = PointFloat(pos) * BLOCKSIZE + BLOCKSIZE / 2;

    clearStatus(STATUS_MOVING);

    clearStatus(STATUS_NEXTSPOTFOUND);
    m_nextSpotAngle = m_drawnAngle;
    clearStatus(STATUS_PICKEDUP);
    m_target.reset();
    m_trackingTarget = false;
    m_pathList.clear();
    m_noCloserPointCount = 0;
}

/*virtual*/
void UnitClass::setSpeeds()
{
    float maxSpeed = m_maxSpeed;

    if (!hasAttribute(OBJECT_AIRUNIT))
    {
        m_maxSpeed += m_maxSpeed * (1.0 - m_owner->getMap()->getCell(SPoint(x, y))->getDifficulty());
        m_maxSpeed *= HEAVILYDAMAGEDSPEEDMULTIPLIER;
    }

    if ((m_speedCap > 0) && (m_speedCap < m_maxSpeed))
        m_maxSpeed = m_speedCap;

    switch (m_drawnAngle)
    {

        case (LEFT):
            m_speed = PointFloat(-m_maxSpeed, 0);
            break;

        case (LEFTUP):
            m_speed = -m_maxSpeed * DIAGONALSPEEDCONST;
            break;

        case (UP):
            m_speed = PointFloat(0, -m_maxSpeed);
            break;

        case (RIGHTUP):
            m_speed.x = m_maxSpeed * DIAGONALSPEEDCONST;
	    m_speed.y = -m_speed.x;
            break;

        case (RIGHT):
            m_speed = PointFloat(m_maxSpeed, 0);
            break;

        case (RIGHTDOWN):
            m_speed = m_maxSpeed * DIAGONALSPEEDCONST;
            break;

        case (DOWN):
            m_speed = PointFloat(0, m_maxSpeed);
            break;

        case (LEFTDOWN):
            m_speed.x = -m_maxSpeed * DIAGONALSPEEDCONST;
	    m_speed.y = -m_speed.x;
	    break;
    }

    m_maxSpeed = maxSpeed;
}


/*virtual*/

bool UnitClass::orderAttack(const ObjectPtr& target)
{
    if (!canAttack(target) ||
        !setDestination(target->getCombatPosition(), STATUS_ATTACKING))
        return false;

    m_target = target;
    m_trackingTarget = true;
    return true;
}

void UnitClass::stop()
{
    // A unit in transit already reserves the next tile. Finish that step.
    const auto tile = getStatus(STATUS_MOVING) ? m_nextSpot : getPosition();
    setDestination(tile * BLOCKSIZE + BLOCKSIZE / 2);
}

bool UnitClass::targeting()
{
    if (m_trackingTarget)
    {
        const auto target = m_target.lock();
        if (!canAttack(target) || !GameMan::Instance()->getObject(target->getObjectID()))
        {
            stop();
        }
        else
        {
            const SPoint aim = target->getCombatPosition();
            const SPoint tile = aim / BLOCKSIZE;
            if (tile != m_destination)
            {
                m_pathList.clear();
                m_checkTimer = 0;
                clearStatus(STATUS_NEXTSPOTFOUND);
                m_destination = tile;
            }
            m_realDestination = aim;
        }
    }
    return attack();
}

void UnitClass::turnLeft()
{
    m_angle += m_turnSpeed * m_adjust;

    if (m_angle >= 7.5)
        m_angle -= 8.0;

    m_drawnAngle = lround(m_angle);
}

void UnitClass::turnRight()
{
    m_angle -= m_turnSpeed * m_adjust;

    if (m_angle < -0.5)
        m_angle += 8;

    m_drawnAngle = lround(m_angle);
}

/*virtual*/
void UnitClass::turn()
{
    if (!getStatus(STATUS_MOVING))
    {
        const int wantedAngle = m_nextSpotAngle;

        if (wantedAngle != -1 && m_drawnAngle != wantedAngle)
        {
            if (getStatus(STATUS_JUSTSTOPPEDMOVING))
            {
                m_angle = wantedAngle;
                m_drawnAngle = lround(m_angle);
            }

            else
            {
                float angleLeft = 0,
		      angleRight = 0;

                if (m_angle > wantedAngle)
                {
                    angleRight = m_angle - wantedAngle;
                    angleLeft = fabs(8 - m_angle) + wantedAngle;
                }

                else if (m_angle < wantedAngle)
                {
                    angleRight = abs(8 - wantedAngle) + m_angle;
                    angleLeft = wantedAngle - m_angle;
                }

                if (angleLeft <= angleRight)
                    turnLeft();
                else
                    turnRight();
            }
        }
    }
}

/*virtual*/
bool UnitClass::canPilot() const
{
    return getOwner() == GameMan::Instance()->LocalPlayer() && getStatus(STATUS_ACTIVE) &&
           !getStatus(STATUS_DESTROYED | STATUS_PICKEDUP) &&
           (getObjectName() == "Trike" || getObjectName() == "Raider" || getObjectName() == "Raider Trike");
}

void UnitClass::beginPilot()
{
    if (m_pilot || !canPilot())
        return;
    m_pilot.emplace(Pilot{m_realDestination, getStatusAll() & (STATUS_DEFAULT | STATUS_ATTACKING),
                          m_target, getPosition() != m_destination || getStatus(STATUS_ATTACKING), m_trackingTarget,
                          -facingOctant() * float(M_PI / 4)});
    stop();
}

void UnitClass::endPilot()
{
    if (!m_pilot)
        return;
    const auto prior = *m_pilot;
    m_pilot.reset();
    if (!canPilot())
        return;
    stop();
    if (prior.hadRoute) {
        if (auto target = prior.target.lock(); target && canAttack(target))
            orderAttack(target);
        else if (!prior.trackingTarget)
            setDestination(prior.previousDestination, prior.previousOrder);
    }
}

void UnitClass::pilotInput(float heading, int throttle, bool trigger)
{
    if (m_pilot) {
        m_pilot->heading = heading;
        m_pilot->throttle = throttle;
        m_pilot->trigger = trigger;
    }
}

bool UnitClass::hasLoadedWeapon() const
{
    return std::any_of(m_weapons.begin(), m_weapons.end(), [](const auto& weapon) { return weapon->loaded(); });
}

void UnitClass::updatePilot()
{
    const float heading = m_pilot->heading;
    const int octant = (int(std::lround(-heading / (M_PI / 4))) % 8 + 8) % 8;
    if (!getStatus(STATUS_MOVING)) {
        setAngle(octant);
        const float stepHeading = -octant * float(M_PI / 4);
        const SPoint step(std::lround(std::cos(stepHeading)), std::lround(std::sin(stepHeading)));
        const auto next = getPosition() + step * m_pilot->throttle;
        if (m_pilot->throttle && canPass(next)) {
            m_nextSpot = next;
            assignToMap(next);
            setStatus(STATUS_MOVING);
            setSpeeds();
            m_speed *= m_pilot->throttle;
        }
    }
    for (const auto& weapon : m_weapons)
        weapon->tickReload();
    if (m_pilot->trigger && !m_weapons.empty()) {
        const auto origin = getCombatPosition();
        auto* map = m_owner->getMap();
        SPoint aim = origin;
        const int range = m_weapons.front()->getRange() * BLOCKSIZE;
        for (int d = 1; d < range; ++d) {
            const SPoint p(origin.x + std::lround(d * std::cos(heading)),
                           origin.y + std::lround(d * std::sin(heading)));
            if (p.x < 0 || p.y < 0 || !map->cellExists(p / BLOCKSIZE))
                break;
            aim = p;
            const auto object = map->getCell(p / BLOCKSIZE)->getGroundObject();
            if (object && object.get() != this)
                break;
        }
        if (aim != origin)
            attackAt(aim, false);
    }
    move();
}

void UnitClass::update(float dt)
{
    ObjectClass::update(dt);
    if (m_checkTimer > 0)
        --m_checkTimer;
    if (m_findTargetTimer > 0)
        --m_findTargetTimer;

    if (getStatus(STATUS_DESTROYED) || !getStatus(STATUS_ACTIVE))
        return;

    if (m_pilot) {
        updatePilot();
        return;
    }

    const bool guarding = GameMan::Instance()->getCampaignMission() && !getStatus(STATUS_MOVING) &&
                          getPosition() == m_destination;
    if ((m_owner->isAI() || guarding) && !m_weapons.empty() && !getStatus(STATUS_ATTACKING) &&
        m_findTargetTimer == 0)
    {
        orderAttack(findTarget());
        m_findTargetTimer = 12;
    }
    if (!targeting())
        navigate();
    move();
    if (getStatus(STATUS_ACTIVE))
        turn();
}

#if 0 
    if (m_badlyDamaged)
    {
        if (m_health <= 0)
        {
            //FIXME: Network game
            //netDestroy();
            return;
        }

        else if (!m_goingToRepairYard
                 && m_owner->isAI()
                 && m_owner->hasRepairYard()
                 && !m_forced
                 && !m_target)
                 //FIXME: What's this supposed to do?
                 && (GamecurrentGame->playerType != CLIENT))
            repair();
    }
}

if (m_smokeFrame != -1)
{
    if (++m_smokeFrame > 2)
        m_smokeFrame = 0;
}

if (m_frameTimer > 0)  //death frame has started
{
    if (m_frameTimer == 1)
        frameChange();

    m_frameTimer--;
}



if (!m_destroyed)
{
    if (m_checkTimer > 0) m_checkTimer--;


    if (m_findTargetTimer > 0) findTargetTimer--;

    if (m_primaryWeaponTimer > 0) primaryWeaponTimer--;

    if (m_secondaryWeaponTimer > 0) secondaryWeaponTimer--;

    if (m_deviationTimer > 0)
    {
        if (--m_deviationTimer == 0)
        { //revert back to real owner
            removeFromSelectionLists();
            setTarget(NULL);
            setGuardPoint(&location);
            setDestination(&location);
            m_owner = m_realOwner;
            m_graphic = DataCache::Instance->getObjPic(GraphicID, getOwner()->getColour());
        }
    }

}
}
#endif 

bool UnitClass::AStarSearch()
{
    auto* map = m_owner->getMap();
    const SPoint start = getPosition();
    const SPoint goal = m_destination;
    if (!map->cellExists(start) || !map->cellExists(goal) || start == goal)
        return false;

    const float initialDistance = blockDistance(start, goal);
    if (initialDistance <= DIAGONALCOST && !canPass(goal))
        return false;

    struct Node {
        float cost = std::numeric_limits<float>::infinity();
        int parent = -1;
    };
    using Candidate = std::tuple<float, float, int, float>;

    const auto index = [map](SPoint tile) { return tile.y * map->w + tile.x; };
    const auto tile = [map](int id) { return SPoint(id % map->w, id / map->w); };
    const int startIndex = index(start);

    std::vector<Node> nodes(map->w * map->h);
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<>> open;
    nodes[startIndex].cost = 0;
    open.emplace(initialDistance, initialDistance, startIndex, 0.0f);

    int bestIndex = startIndex;
    float bestDistance = initialDistance;
    int expanded = 0;
    const int searchLimit = Settings::Instance()->GetMaxSearchPath();
    const bool airUnit = hasAttribute(OBJECT_AIRUNIT);

    while (!open.empty()) {
        const auto [estimate, distance, current, cost] = open.top();
        open.pop();
        if (cost != nodes[current].cost)
            continue;

        if (distance < bestDistance ||
            (bestIndex != startIndex && distance == bestDistance && cost < nodes[bestIndex].cost)) {
            bestDistance = distance;
            bestIndex = current;
            if (distance == 0)
                break;
        }

        if (expanded >= searchLimit)
            continue;
        ++expanded;
        const auto from = tile(current);
        for (int direction = 0; direction < NUM_ANGLES; ++direction) {
            const auto next = map->getMapPos(direction, from);
            if (!canPass(next))
                continue;

            const bool diagonal = next.x != from.x && next.y != from.y;
            const float difficulty = airUnit ? 1.0f : map->getCell(next)->getDifficulty();
            const float nextCost = cost + (diagonal ? DIAGONALCOST : 1.0f) * difficulty;
            const int nextIndex = index(next);
            auto& node = nodes[nextIndex];
            if (nextCost >= node.cost)
                continue;
            node = {nextCost, current};

            const float remaining = blockDistance(next, goal);
            open.emplace(nextCost + remaining, remaining, nextIndex, nextCost);
        }
    }

    for (int current = bestIndex; current != startIndex; current = nodes[current].parent)
        m_pathList.emplace_front(tile(current));

    return bestIndex != startIndex;
}
