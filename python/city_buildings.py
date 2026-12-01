from functools import partial

from city import buildings
from StructureClass import Structure
from GameDataClass import GameDataConst


class CitySprite(GameDataConst):
    def __init__(self, sprite):
        super().__init__()
        self.filename = f"CITY:{sprite}.pcx"
        self.type = "PCX"


class CityBuilding(Structure):
    def __init__(self, sprite, width, health, power, construction_size=None):
        super().__init__()
        self.size = (width, width)
        self.health = self.maxHealth = health
        self.powerRequirement = power
        self.viewRange = 2
        self.graphic = f"city.{sprite}"
        self.firstAnimFrame = self.lastAnimFrame = 0
        if construction_size is not None:
            self.construction_size = construction_size
            self.construction_graphic = f"city.{sprite}_full"


city_objects = {}
for name, (sprite, width, cost, health, power) in buildings.items():
    construction_size = (4, 4) if name == "Airport" else None
    city_objects[name] = partial(CityBuilding, sprite, width, health, power, construction_size)
    city_objects[f"city.{sprite}"] = partial(CitySprite, sprite)

city_objects["city.airport_full"] = partial(CitySprite, "airport_full")

construction = [(name, data[2]) for name, data in buildings.items()]
# Prices and nominal power in DuneCity's ObjectData.ini.default.
infrastructure = {
    "Road": (10, 0), "Windtrap": (300, -100), "Refinery": (400, 30),
    "Spice Silo": (300, 5), "Barracks": (300, 10), "Light Fctry": (400, 20),
    "Heavy Fctry": (600, 35), "Star Port": (500, 50), "Outpost": (400, 30),
    "Wall": (50, 0), "Turret": (125, 10), "R-Turret": (250, 25),
    "Repair Yard": (700, 20), "Hi-Tech": (500, 35), "IX": (500, 40),
    "Palace": (2000, 100), "WOR": (400, 20),
}
construction.extend((name, price) for name, (price, power) in infrastructure.items())
nominal_power = {name: power for name, (price, power) in infrastructure.items()}

# Factory, credit price, build time in Doon Lunacy seconds, minimum tech,
# eligible houses (Atreides, Ordos, Harkonnen, Sardaukar, Fremen, Mercenary),
# and any building required when ordering.
all_houses = "AOHSFM"
unit_plans = {
    "Soldier": ("Barracks", 60, 4, 1, all_houses, ""),
    "Trooper": ("WOR", 100, 7, 1, all_houses, ""),
    "Tank": ("Heavy Fctry", 300, 8, 1, all_houses, ""),
    "Siege Tank": ("Heavy Fctry", 600, 12, 6, all_houses, ""),
    "Launcher": ("Heavy Fctry", 450, 9, 5, all_houses, ""),
    "Devastator": ("Heavy Fctry", 800, 13, 1, "HSFM", "IX"),
    "Sonic Tank": ("Heavy Fctry", 600, 13, 1, "ASFM", "IX"),
    "Deviator": ("Heavy Fctry", 750, 10, 1, "O", "IX"),
    "Ornithopter": ("Hi-Tech", 600, 12, 7, "AOSFM", "IX"),
    "Quad": ("Light Fctry", 200, 6, 3, all_houses, ""),
    "Trike": ("Light Fctry", 150, 5, 1, "ASFM", ""),
    "Raider Trike": ("Light Fctry", 150, 5, 1, "OSFM", ""),
    "Harvester": ("Heavy Fctry", 300, 8, 1, all_houses, ""),
    "MCV": ("Heavy Fctry", 900, 10, 4, all_houses, ""),
    "Carryall": ("Hi-Tech", 800, 8, 1, all_houses, ""),
}


def factory_plans(factory, house, tech):
    side = all_houses[house]
    for unit, (producer, cost, seconds, minimum, houses, prerequisite) in unit_plans.items():
        if side == "O" and unit == "Siege Tank":
            minimum = 7
        if side == "H" and unit == "Quad":
            minimum = 1
        if factory == producer and side in houses and tech >= minimum:
            yield (unit, cost, seconds, prerequisite)
