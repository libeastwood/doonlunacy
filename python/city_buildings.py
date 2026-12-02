from functools import partial

from city import buildings
from StructureClass import Structure, Builder
from UnitClass import AirUnit
from GameDataClass import GameDataConst


class CitySprite(GameDataConst):
    def __init__(self, sprite, transparent_index=None):
        super().__init__()
        self.filename = f"CITY:{sprite}.pcx"
        self.type = "PCX"
        if transparent_index is not None:
            self.transparent_index = transparent_index


def configure_city_building(building, sprite, width, health, power):
    building.size = (width, width)
    building.health = building.maxHealth = health
    building.powerRequirement = power
    building.viewRange = 2
    building.graphic = f"city.{sprite}"
    building.firstAnimFrame = building.lastAnimFrame = 0


class CityBuilding(Structure):
    def __init__(self, sprite, width, health, power, construction_size=None):
        super().__init__()
        configure_city_building(self, sprite, width, health, power)
        if construction_size is not None:
            self.construction_size = construction_size
            self.construction_graphic = f"city.{sprite}_full"


class CityAirport(Builder):
    free_plane_seconds = 300

    def __init__(self):
        super().__init__()
        sprite, width, _, health, power = buildings["Airport"]
        configure_city_building(self, sprite, width, health, power)
        self.construction_size = (4, 4)
        self.construction_graphic = "city.airport_full"


class CityAirplane(AirUnit):
    def __init__(self):
        super().__init__()
        self.graphic = "city.city_plane"
        self.health = self.maxHealth = 150
        self.viewRange = 3
        self.speed = 1.8
        self.turnSpeed = .099


city_objects = {}
for name, (sprite, width, cost, health, power) in buildings.items():
    city_objects[name] = CityAirport if name == "Airport" else partial(CityBuilding, sprite, width, health, power)
    city_objects[f"city.{sprite}"] = partial(CitySprite, sprite)

city_objects["City Airplane"] = CityAirplane
city_objects["city.city_plane"] = partial(CitySprite, "city_plane", transparent_index=6)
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
# One configured DuneCity build-time unit takes 15 simulation cycles at 16 ms.
build_time_seconds = 15 * 0.016
all_houses = "AOHSFM"
unit_plans = {
    "City Airplane": ("Airport", 1500, 57.6, 1, all_houses, ""),
    "Soldier": ("Barracks", 60, 32 * build_time_seconds, 1, all_houses, ""),
    "Trooper": ("WOR", 100, 56 * build_time_seconds, 1, all_houses, ""),
    "Tank": ("Heavy Fctry", 300, 64 * build_time_seconds, 1, all_houses, ""),
    "Siege Tank": ("Heavy Fctry", 600, 96 * build_time_seconds, 6, all_houses, ""),
    "Launcher": ("Heavy Fctry", 450, 72 * build_time_seconds, 5, all_houses, ""),
    "Devastator": ("Heavy Fctry", 800, 104 * build_time_seconds, 1, "HSFM", "IX"),
    "Sonic Tank": ("Heavy Fctry", 600, 104 * build_time_seconds, 1, "ASFM", "IX"),
    "Deviator": ("Heavy Fctry", 750, 80 * build_time_seconds, 1, "O", "IX"),
    "Ornithopter": ("Hi-Tech", 600, 96 * build_time_seconds, 7, "AOSFM", "IX"),
    "Quad": ("Light Fctry", 200, 48 * build_time_seconds, 3, all_houses, ""),
    "Trike": ("Light Fctry", 150, 40 * build_time_seconds, 1, "ASFM", ""),
    "Raider Trike": ("Light Fctry", 150, 40 * build_time_seconds, 1, "OSFM", ""),
    "Harvester": ("Heavy Fctry", 300, 64 * build_time_seconds, 1, all_houses, ""),
    "MCV": ("Heavy Fctry", 900, 80 * build_time_seconds, 4, all_houses, ""),
    "Carryall": ("Hi-Tech", 800, 64 * build_time_seconds, 1, all_houses, ""),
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
