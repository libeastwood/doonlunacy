#include "FormationPlanner.h"

#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace FormationPlanner;

void require(bool result, const char* message)
{
    if (!result)
        throw std::runtime_error(message);
}

int main() try
{
    std::vector<Member> army;
    for (Kind kind : {MCV, Launcher, SiegeTank, LightVehicle, Harvester, Infantry, SonicTank, Armour}) {
        const auto id = static_cast<uint32_t>(army.size() + 1);
        army.push_back({id, kind, {2, static_cast<int>(id * 3)}, roleOf(kind),
                        kind == MCV ? .25f : 1.0f, kind == Infantry});
    }
    const Coord target{18, 12};
    const auto canStand = [](const Member&, Coord tile) {
        return !(tile == Coord{18, 11} || tile == Coord{17, 13});
    };
    for (const auto shape : kShapes) {
        const auto plan1 = plan(army, target, 25, 25, canStand, 1, shape);
        require(plan1.formation && plan1.groupSpeed == .25f, "group pace");
        require(plan1.slotFor(1) == target, "MCV outside protected centre");
        require(plan1.slotFor(5).isInvalid(), "harvester joined");
        auto reversed = army;
        std::reverse(reversed.begin(), reversed.end());
        const auto plan2 = plan(reversed, target, 25, 25, canStand, 1, shape);
        std::set<std::pair<int, int>> slots;
        for (const auto& [id, tile] : plan1.slots) {
            require(plan2.slotFor(id) == tile, "input order changed layout");
            require(tile.x >= 0 && tile.y >= 0 && tile.x < 25 && tile.y < 25 &&
                    canStand(army[id-1], tile), "unusable slot");
            require(slots.emplace(tile.x, tile.y).second, "shared ground slot");
            if (id != 7)
                require(!inSonicLane(plan1.slotFor(7), tile, plan1.forward), "blocked sonic lane");
        }
        require(slots.size() == 7, "missing member");
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
