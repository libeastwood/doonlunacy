#include "objects/CitySandworm.h"
#include "MapClass.h"

#include <algorithm>
#include <queue>
#include <vector>

CitySandworm::CitySandworm(const PlayerClass& owner) : GroundUnit(owner, "Sandworm")
{
}

bool CitySandworm::canPass(UPoint tile)
{
    auto* map = getOwner().getMap();
    return map->cellExists(tile) && !map->getCell(tile)->isRock() && UnitClass::canPass(tile);
}

void CitySandworm::update(float dt)
{
    if (!m_pilot && !getStatus(STATUS_DESTROYED)) {
        m_huntDelay -= dt;
        if (m_huntDelay <= 0) {
            m_huntDelay = 1;
            hunt();
        }
    }
    GroundUnit::update(dt);
}

void CitySandworm::hunt()
{
    auto* map = getOwner().getMap();
    const SPoint start = getPosition();
    if (!map->cellExists(start))
        return;
    // Find prey and a reachable sand tile beside it in a single search.
    struct Visit { SPoint tile; int distance; };
    std::queue<Visit> frontier;
    std::vector<bool> visited(map->w * map->h);
    frontier.push({start, 0});
    visited[start.y*map->w + start.x] = true;
    int bestScore = 0;
    ObjectPtr prey;
    SPoint approach;
    while (!frontier.empty()) {
        const auto [tile, distance] = frontier.front();
        frontier.pop();
        for (int dir = 0; dir < NUM_ANGLES; ++dir) {
            const SPoint next = map->getMapPos(dir, tile);
            if (!map->cellExists(next) || map->getCell(next)->isRock())
                continue;
            auto occupant = map->getCell(next)->getGroundObject();
            if (occupant) {
                if (!occupant->hasAttribute(OBJECT_GROUNDUNIT) || occupant->getObjectName() == "Sandworm" ||
                    occupant->getStatus(STATUS_DESTROYED | STATUS_PICKEDUP))
                    continue;
                const auto& name = occupant->getObjectName();
                const bool wheeled = name == "Quad" || name == "Trike" || name == "Raider" || name == "Raider Trike";
                int score = occupant->hasAttribute(OBJECT_INFANTRY) ? 100 : wheeled ? 5000 : 1000;
                if (occupant->getStatus(STATUS_MOVING | STATUS_ATTACKING))
                    score *= 4;
                score /= distance + 1;
                if (distance == 0)
                    score *= 2;
                if (score > bestScore) {
                    bestScore = score;
                    prey = occupant;
                    approach = tile;
                }
            } else if (distance + 1 < getViewRange() * 2) {
                const int index = next.y*map->w + next.x;
                if (!visited[index]) {
                    visited[index] = true;
                    frontier.push({next, distance + 1});
                }
            }
        }
    }
    if (!prey)
        return;
    if (approach == start) {
        if (prey->destroy() && ++m_meals >= 3)
            destroy();
        m_huntDelay = 3;
    } else if (approach != m_destination) {
        setDestination(approach * BLOCKSIZE + BLOCKSIZE / 2);
    }
}
