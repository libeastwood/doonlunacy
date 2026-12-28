#pragma once
#include <string_view>

namespace LiveGraphics {
// The four authored rigs keep their original wire IDs.
inline constexpr std::string_view modelNames[] = {
    "Trike",
    "Harvester",
    "Windtrap",
    "Refinery",
    "Carryall",
    "Frigate",
    "Ornithopter",
    "Deviator",
    "Devastator",
    "MCV",
    "Launcher",
    "Quad",
    "Raider",
    "Sandworm",
    "SiegeTank",
    "SonicTank",
    "Tank",
    "Fremen",
    "Infantry",
    "Saboteur",
    "Sardaukar",
    "Trooper",
    "CityAirplane",
    "Barracks",
    "ConstructionYard",
    "LightFactory",
    "HeavyFactory",
    "HighTechFactory",
    "Starport",
    "WOR",
    "Palace",
    "IX",
    "Radar",
    "RepairYard",
    "RocketTurret",
    "GunTurret",
    "Silo",
    "Wall",
    "Residential Zone",
    "Commercial Zone",
    "Industrial Zone",
    "Park",
    "Police Station",
    "Nuclear Plant",
    "Stadium",
    "Airport",
};
inline constexpr int modelCount = sizeof(modelNames) / sizeof(modelNames[0]);

enum Relief : int {
    Sand = modelCount, Dunes, Rock, Mountain, Spice, ThickSpice, ModelLimit
};

constexpr int modelIndex(std::string_view name)
{
    // Canonical scenario names and aliases from the Python game registries.
    if (name == "Carryall") return 4;
    if (name == "Frigate") return 5;
    if (name == "Ornithopter") return 6;
    if (name == "Deviator") return 7;
    if (name == "Devastator") return 8;
    if (name == "Harvester") return 1;
    if (name == "MCV") return 9;
    if (name == "Launcher") return 10;
    if (name == "Quad") return 11;
    if (name == "Raider") return 12;
    if (name == "Raider Trike") return 12;
    if (name == "Sandworm") return 13;
    if (name == "Siege Tank") return 14;
    if (name == "Sonic Tank") return 15;
    if (name == "Tank") return 16;
    if (name == "Trike") return 0;
    if (name == "Fremen") return 17;
    if (name == "Fremens") return 17;
    if (name == "Infantry") return 18;
    if (name == "Saboteur") return 19;
    if (name == "Sardaukar") return 20;
    if (name == "Sardaukars") return 20;
    if (name == "Soldier") return 18;
    if (name == "Trooper") return 21;
    if (name == "Troopers") return 21;
    if (name == "City Airplane") return 22;
    if (name == "Barracks") return 23;
    if (name == "Const Yard") return 24;
    if (name == "Light Fctry") return 25;
    if (name == "Heavy Fctry") return 26;
    if (name == "Hi-Tech") return 27;
    if (name == "Star Port") return 28;
    if (name == "WOR") return 29;
    if (name == "Palace") return 30;
    if (name == "IX") return 31;
    if (name == "Outpost") return 32;
    if (name == "Radar") return 32;
    if (name == "Refinery") return 3;
    if (name == "Repair") return 33;
    if (name == "Repair Yard") return 33;
    if (name == "R-Turret") return 34;
    if (name == "Turret") return 35;
    if (name == "Spice Silo") return 36;
    if (name == "Wall") return 37;
    if (name == "Windtrap") return 2;
    if (name == "Residential Zone") return 38;
    if (name == "Commercial Zone") return 39;
    if (name == "Industrial Zone") return 40;
    if (name == "Park") return 41;
    if (name == "Police Station") return 42;
    if (name == "Nuclear Plant") return 43;
    if (name == "Stadium") return 44;
    if (name == "Airport") return 45;
    return -1;
}
}
