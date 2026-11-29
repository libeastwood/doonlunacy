#include "objects/RefineryClass.h"

RefineryClass::RefineryClass(const PlayerClass& owner) : StructureClass(owner, "Refinery")
{
}

void RefineryClass::update(float dt)
{
    StructureClass::update(dt);
    if (m_harvesterPending && !getStatus(STATUS_DESTROYED) && deployUnitNearby("Harvester"))
        m_harvesterPending = false;
}
