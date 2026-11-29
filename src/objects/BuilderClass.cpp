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

bool BuilderClass::canBuildRefinery() const
{
    return getObjectName() == "Const Yard" && !getStatus(STATUS_DESTROYED) &&
           getOwner().getCredits() >= refineryCost;
}

bool BuilderClass::placeRefinery(PlayerClass& player, SPoint tile) const
{
    if (player != getOwner() || !canBuildRefinery())
        return false;

    auto* map = player.getMap();
    // Match the footprint in the refinery's structure definition.
    constexpr int width = 3;
    constexpr int height = 2;
    for (int row = 0; row < height; ++row)
        for (int column = 0; column < width; ++column) {
            const auto position = tile + SPoint(column, row);
            if (!map->cellExists(position))
                return false;
            auto* cell = map->getCell(position);
            if (!cell->isRock() || cell->isMountain() || cell->hasAGroundObject())
                return false;
        }

    // The new building must touch the base, with up to one empty tile between.
    const auto yard = getPosition();
    const Rect reach(yard - SPoint(2, 2),
                     UPoint((w + BLOCKSIZE - 1) / BLOCKSIZE + 4,
                            (h + BLOCKSIZE - 1) / BLOCKSIZE + 4));
    if (!reach.containsPartial(Rect(tile, UPoint(width, height))))
        return false;

    const auto refinery = player.placeStructure(getObjectID(), yard, "Refinery", tile);
    if (!refinery)
        return false;
    player.spendCredits(refineryCost);
    static_cast<StructureClass&>(*refinery).setJustPlaced();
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
