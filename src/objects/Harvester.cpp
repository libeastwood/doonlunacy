#include "objects/Harvester.h"

#include <algorithm>
#include <queue>

#include "GameMan.h"
#include "objects/RefineryClass.h"

namespace {
constexpr int harvestPerSecond = 10;

bool ownedRefinery(const ObjectPtr& object, const PlayerClass& owner)
{
    return object && object->getOwner() == owner && !object->getStatus(STATUS_DESTROYED) &&
           dynamic_cast<const RefineryClass*>(object.get());
}
}

Harvester::Harvester(const PlayerClass& owner) : GroundUnit(owner, "Harvester") {}

bool Harvester::besideRefinery(SPoint tile) const
{
    auto* map = getOwner().getMap();
    for (int direction = 0; direction < NUM_ANGLES; ++direction) {
        const SPoint next = map->getMapPos(direction, tile);
        if (map->cellExists(next) && ownedRefinery(map->getCell(next)->getGroundObject(), getOwner()))
            return true;
    }
    return false;
}

std::optional<SPoint> Harvester::findWorkTile(bool deliver)
{
    auto* map = getOwner().getMap();
    std::queue<SPoint> pending;
    std::vector<bool> visited(map->w * map->h);
    const auto start = getPosition();
    pending.push(start);
    visited[start.y * map->w + start.x] = true;
    while (!pending.empty()) {
        const auto tile = pending.front();
        pending.pop();
        if (deliver ? besideRefinery(tile) : map->getCell(tile)->hasSpice())
            return tile;
        for (int direction = 0; direction < NUM_ANGLES; ++direction) {
            const SPoint next = map->getMapPos(direction, tile);
            if (!map->cellExists(next))
                continue;
            const auto index = next.y * map->w + next.x;
            if (!visited[index] && canPass(next)) {
                visited[index] = true;
                pending.push(next);
            }
        }
    }
    return {};
}

bool Harvester::setDestination(ConstSPoint point, uint32_t status)
{
    auto* map = getOwner().getMap();
    const SPoint tile = point / BLOCKSIZE;
    if (status == STATUS_DEFAULT && map->cellExists(tile)) {
        auto* cell = map->getCell(tile);
        if (ownedRefinery(cell->getGroundObject(), getOwner())) {
            UnitClass::stop();
            m_working = true;
            m_returning = m_cargo > 0;
            m_workDelay = 0;
            return true;
        }
        m_working = cell->hasSpice() && cell->isExplored(getOwner().getPlayerNumber());
        m_returning = m_cargo == cargoCapacity;
    }
    return GroundUnit::setDestination(point, status);
}

void Harvester::beginPilot()
{
    if (!m_pilot && canPilot())
        m_resumeWork = m_working;
    UnitClass::beginPilot();
}

void Harvester::endPilot()
{
    const bool resume = m_pilot && canPilot() && m_resumeWork;
    const bool returning = m_returning;
    UnitClass::endPilot();
    if (resume) {
        m_working = true;
        m_returning = returning;
    }
}

void Harvester::stop()
{
    m_working = false;
    UnitClass::stop();
}

bool Harvester::collectSpice(SPoint tile)
{
    auto* cell = getOwner().getMap()->getCell(tile);
    if (!cell->hasSpice() || m_cargo == cargoCapacity)
        return false;
    m_cargo += cell->harvestSpice(std::min(harvestPerSecond, cargoCapacity - m_cargo));
    m_returning = m_cargo == cargoCapacity;
    return true;
}

void Harvester::deliverSpice()
{
    GameMan::Instance()->GetPlayer(getOwner().getHouse()).addCredits(m_cargo);
    m_cargo = 0;
    m_returning = false;
}

void Harvester::update(float dt)
{
    GroundUnit::update(dt);
    if (!getStatus(STATUS_ACTIVE) || getStatus(STATUS_DESTROYED | STATUS_PICKEDUP | STATUS_MOVING))
        return;
    if (m_pilot ? m_pilot->throttle != 0 : !m_working || getPosition() != m_destination)
        return;

    m_workDelay -= dt;
    if (m_workDelay > 0)
        return;
    m_workDelay = 1;
    const auto here = getPosition();
    if (m_pilot) {
        if (besideRefinery(here)) {
            if (m_cargo > 0)
                deliverSpice();
        } else {
            collectSpice(here);
        }
        return;
    }

    if (!m_returning && collectSpice(here))
        return;
    if (m_returning && besideRefinery(here))
        deliverSpice();
    const auto tile = findWorkTile(m_returning);
    if (tile)
        GroundUnit::setDestination(*tile * BLOCKSIZE + BLOCKSIZE / 2);
    else if (m_cargo > 0)
        m_returning = true;
}
