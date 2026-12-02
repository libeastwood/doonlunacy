#include "Network/MatchOrders.h"
#include "Network/GameStateDigest.h"
#include "GameMan.h"
#include "CampaignCheckpoint.h"
#include "ResMan.h"
#include "Settings.h"
#include "objects/BuilderClass.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>

bool moveUnitGroup(MapClass& map, SPoint destination, std::vector<UnitClass*> units)
{
    if (units.empty() || !map.cellExists(destination))
        return false;
    const auto distanceSquared = [](SPoint first, SPoint second) {
        const int dx = first.x - second.x;
        const int dy = first.y - second.y;
        return dx * dx + dy * dy;
    };
    bool accepted = false;
    std::vector<SPoint> tiles;
    tiles.reserve(map.w * map.h);
    for (int y = 0; y < map.h; ++y)
        for (int x = 0; x < map.w; ++x)
            tiles.emplace_back(x, y);

    std::stable_sort(tiles.begin(), tiles.end(), [destination, distanceSquared](SPoint first, SPoint second) {
        return distanceSquared(first, destination) < distanceSquared(second, destination);
    });

    for (const auto& tile : tiles) {
        auto closest = units.end();
        int distance = 0;
        for (auto unit = units.begin(); unit != units.end(); ++unit) {
            const bool canStay = (*unit)->getPosition() == tile &&
                                 !(*unit)->getStatus(STATUS_MOVING);
            if (!canStay && !(*unit)->canPass(tile))
                continue;
            const int candidate = distanceSquared((*unit)->getPosition(), tile);
            if (closest == units.end() || candidate < distance) {
                closest = unit;
                distance = candidate;
            }
        }
        if (closest == units.end())
            continue;

        accepted |= (*closest)->setDestination(tile * BLOCKSIZE + BLOCKSIZE / 2, STATUS_DEFAULT);
        units.erase(closest);
        if (units.empty())
            break;
    }
    return accepted;
}

bool applyPlayerOrder(GameMan &game, const PlayerOrder &order) {
    auto &player = game.LocalPlayer();
    if (order.kind == OrderKind::Tax || order.kind == OrderKind::Police) {
        if (!game.isCityGame())
            return false;
        if (order.kind == OrderKind::Tax && (order.x == 1 || order.x == -1))
            game.changeCityTax(order.x);
        else if (order.kind == OrderKind::Police && (order.x == -25 || order.x == 100))
            game.changePoliceFunding(order.x);
        else
            return false;
        return true;
    }
    auto object = game.getObject(order.object);
    if (!object || object->getOwner() != player || object->getStatus(STATUS_DESTROYED | STATUS_PICKEDUP))
        return false;
    const auto unit = std::dynamic_pointer_cast<UnitClass>(object);
    const auto builder = std::dynamic_pointer_cast<BuilderClass>(object);
    auto *map = game.GetMap();
    const bool tile = order.x >= 0 && order.y >= 0 && order.x < map->w && order.y < map->h;
    switch (order.kind) {
    case OrderKind::Build:
        return tile && builder &&
               map->getCell(SPoint(order.x, order.y))->isExplored(player.getPlayerNumber()) &&
               builder->placeBuilding(player, SPoint(order.x, order.y), order.argument);
    case OrderKind::Produce:
        return builder && builder->queueUnit(player, order.argument);
    case OrderKind::Deploy:
        return game.deployCityMCV(object);
    case OrderKind::Stop:
        if (!unit)
            return false;
        unit->stop();
        return true;
    case OrderKind::Attack: {
        const auto target = game.getObject(order.argument);
        return unit && target && !target->getStatus(STATUS_DESTROYED) &&
               target->getOwner().getTeam() != player.getTeam() && map->cellExists(target->getPosition()) &&
               map->getCell(target->getPosition())->isExplored(player.getPlayerNumber()) &&
               unit->orderAttack(target);
    }
    case OrderKind::Formation: {
        const float speed = std::bit_cast<float>(order.argument);
        if (!unit || !tile || !std::isfinite(speed) || speed <= 0 || speed > unit->getSpeed())
            return false;
        unit->setFormationDestination(SPoint(order.x, order.y), speed);
        return true;
    }
    case OrderKind::Move:
    case OrderKind::ForceAttack:
        return unit && order.x >= 0 && order.y >= 0 && order.x < map->w * BLOCKSIZE &&
               order.y < map->h * BLOCKSIZE &&
               unit->setDestination(SPoint(order.x, order.y),
                                    order.kind == OrderKind::Move ? STATUS_DEFAULT : STATUS_ATTACKING);
    default:
        return false;
    }
}

uint64_t matchStateDigest(GameMan &game) {
    GameStateDigest::Hasher hash;
    for (const auto &house : game.GetPlayers()) {
        hash.mixInt32(house.getCredits());
        hash.mixInt32(house.getStoredSpice());
    }
    for (auto group = game.getObjectsBegin(); group != game.getObjectsEnd(); ++group)
        for (const auto &[id, object] : group->second) {
            hash.mixUint32(id);
            for (unsigned char c : object->getObjectName())
                hash.mixUint8(c);
            hash.mixInt32(object->getOwner().getHouse());
            hash.mixInt32(object->getHealth());
            hash.mixInt32(object->orderDestination().x);
            hash.mixInt32(object->orderDestination().y);
            hash.mixInt32(object->getRealPosition().x);
            hash.mixInt32(object->getRealPosition().y);
            hash.mixUint32(object->getStatusAll() & ~(STATUS_SELECTED | STATUS_CONTROLLABLE));
            if (const auto *builder = dynamic_cast<BuilderClass *>(object.get()))
                if (const auto *order = builder->queuedUnit())
                    for (unsigned char c : order->unit)
                        hash.mixUint8(c);
        }
    for (unsigned char c : game.cityCaption())
        hash.mixUint8(c);
    return hash.value();
}

uint64_t matchContentDigest(int mission) {
    return matchContentDigest(mission, Settings::Instance()->GetGameSpeed());
}

uint64_t matchContentDigest(int mission, int gameSpeed) {
    namespace fs = std::filesystem;
    GameStateDigest::Hasher hash;
    for (unsigned char c : ResMan::Instance()->readText(cityCampaignPath(mission)))
        hash.mixUint8(c);
    std::set<fs::path> scripts;
    const fs::path directory = fs::path(Settings::Instance()->GetGameDir()) / "python";
    for (const auto &entry : fs::recursive_directory_iterator(directory))
        if (entry.is_regular_file() && entry.path().extension() == ".py")
            scripts.insert(fs::relative(entry.path(), directory));
    for (const auto &script : scripts) {
        for (unsigned char c : script.generic_string())
            hash.mixUint8(c);
        hash.mixUint8(0);
        std::ifstream stream(directory / script, std::ios::binary);
        if (!stream)
            throw std::runtime_error("Could not read match rules");
        char c;
        while (stream.get(c))
            hash.mixUint8(static_cast<unsigned char>(c));
        if (!stream.eof())
            throw std::runtime_error("Could not read match rules");
        hash.mixUint8(0);
    }
    hash.mixInt32(gameSpeed);
    return hash.value();
}
