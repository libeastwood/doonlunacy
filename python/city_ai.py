"""QuantBot settings for city games. Strategies and tempos match DuneCity 1.0.880."""

from city_buildings import factory_plans

strategy_mode = "Fixed:Tuned,Swarm"
# Optional named weights for Random mode. Empty strings use the upstream defaults.
mix_weights = ""
tempo_weights = ""

slots = ("Tank", "Siege Tank", "Launcher", "Devastator", "Sonic Tank", "Deviator",
         "Ornithopter", "Trike", "Raider Trike", "Quad")
houses = ("Atreides", "Ordos", "Harkonnen", "Sardaukar", "Fremen", "Mercenary")

# Configured opening shares, before the technology-dependent light-vehicle split.
opening = {
    "Atreides": (5, 10, 35, 35, 15, 0, 0, 0),
    "Ordos": (25, 25, 0, 25, 25, 0, 0, 0),
    "Harkonnen": (17, 17, 50, 16, 0, 0, 0, 0),
    "Sardaukar": (5, 40, 45, 0, 10, 0, 0, 0),
    "Fremen": (50, 10, 27, 0, 13, 0, 0, 0),
    "Mercenary": (30, 30, 30, 5, 10, 0, 0, 0),
}

# Each row uses the ten slots above. Band zero is the high-tech default.
tuned = {
    "Atreides": {
        0: (9, 20, 13, 0, 22, 0, 13, 10, 0, 13),
        3: (0, 0, 0, 0, 0, 0, 0, 50, 0, 50),
        4: (50, 0, 0, 0, 0, 0, 0, 20, 0, 30),
        5: (40, 0, 25, 0, 0, 0, 0, 15, 0, 20),
        6: (30, 25, 20, 0, 0, 0, 0, 10, 0, 15),
    },
    "Ordos": {
        0: (9, 17, 7, 0, 0, 13, 27, 0, 7, 20),
        3: (0, 0, 0, 0, 0, 0, 0, 0, 50, 50),
        4: (50, 0, 0, 0, 0, 0, 0, 0, 20, 30),
        5: (40, 0, 25, 0, 0, 0, 0, 0, 15, 20),
    },
    "Harkonnen": {
        0: (14, 16, 15, 22, 0, 0, 0, 0, 0, 33),
        4: (50, 0, 0, 0, 0, 0, 0, 0, 0, 50),
        5: (40, 0, 25, 0, 0, 0, 0, 0, 0, 35),
        6: (30, 25, 20, 0, 0, 0, 0, 0, 0, 25),
    },
    "Sardaukar": {
        3: (0, 0, 0, 0, 0, 0, 0, 30, 30, 40),
        4: (50, 0, 0, 0, 0, 0, 0, 15, 15, 20),
        5: (40, 0, 25, 0, 0, 0, 0, 10, 10, 15),
        6: (30, 25, 20, 0, 0, 0, 0, 8, 7, 10),
    },
    "Fremen": {
        0: (11, 10, 13, 5, 8, 0, 18, 11, 13, 11),
        2: (0, 0, 0, 0, 0, 0, 0, 50, 50, 0),
        3: (0, 0, 0, 0, 0, 0, 0, 30, 30, 40),
        4: (50, 0, 0, 0, 0, 0, 0, 15, 15, 20),
        5: (40, 0, 25, 0, 0, 0, 0, 10, 10, 15),
        6: (30, 25, 20, 0, 0, 0, 0, 8, 7, 10),
    },
    "Mercenary": {
        2: (0, 0, 0, 0, 0, 0, 0, 50, 50, 0),
        3: (0, 0, 0, 0, 0, 0, 0, 30, 30, 40),
        4: (50, 0, 0, 0, 0, 0, 0, 15, 15, 20),
        5: (40, 0, 25, 0, 0, 0, 0, 10, 10, 15),
        6: (30, 25, 20, 0, 0, 0, 0, 8, 7, 10),
    },
}


def house_setup(house, tech):
    name = houses[house]
    types = {unit for plant in ("Heavy Fctry", "Light Fctry", "Hi-Tech")
             for unit, *_ in factory_plans(plant, house, tech)}
    return (opening[name], tuned[name].get(tech, tuned[name].get(0, (0,) * len(slots))),
            tuple(unit in types for unit in slots))
