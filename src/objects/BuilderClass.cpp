#include <algorithm>

#include "MapClass.h"
#include "objects/BuilderClass.h"

namespace {
constexpr UnitProduction infantry{"Infantry", 100, 3};
constexpr UnitProduction quad{"Quad", 200, 5};

const UnitProduction* productionFor(const std::string& structure)
{
    if (structure == "Barracks")
        return &infantry;
    if (structure == "Light Fctry")
        return &quad;
    return nullptr;
}
}

BuilderClass::BuilderClass(const PlayerClass& newOwner, const std::string& structureName, uint32_t attribute)
    : StructureClass(newOwner, structureName, attribute | OBJECT_BUILDER),
      m_recipe(productionFor(structureName))
{
}

bool BuilderClass::canProduceUnit() const
{
    return m_recipe && !getStatus(STATUS_DESTROYED) &&
           (m_producing || getOwner().getCredits() >= m_recipe->cost);
}

bool BuilderClass::queueUnit(PlayerClass& player)
{
    if (player != getOwner() || m_producing || !canProduceUnit() || !player.spendCredits(m_recipe->cost))
        return false;

    m_trainingTime = m_recipe->seconds;
    m_producing = true;
    return true;
}

void BuilderClass::update(float dt)
{
    StructureClass::update(dt);
    if (!m_producing || getStatus(STATUS_DESTROYED))
        return;

    m_trainingTime = std::max(0.0f, m_trainingTime - dt);
    if (m_trainingTime > 0)
        return;

    const auto& owner = getOwner();
    auto* map = owner.getMap();
    const auto position = getPosition();
    const int right = position.x + (w + BLOCKSIZE - 1) / BLOCKSIZE;
    const int bottom = position.y + (h + BLOCKSIZE - 1) / BLOCKSIZE;
    for (int row = position.y - 1; row <= bottom; ++row)
        for (int column = position.x - 1; column <= right; ++column)
        {
            if (column >= position.x && column < right && row >= position.y && row < bottom)
                continue;
            const SPoint tile(column, row);
            if (!map->cellExists(tile))
                continue;
            auto* cell = map->getCell(tile);
            if (!cell->isMountain() && !cell->hasAGroundObject() && owner.placeUnit(m_recipe->unit, tile))
            {
                m_producing = false;
                return;
            }
        }
}

// vim:ts=8:sw=4:et
