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
    def __init__(self, sprite, width, health, power):
        super().__init__()
        self.size = (width, width)
        self.health = self.maxHealth = health
        self.powerRequirement = power
        self.viewRange = 2
        self.graphic = f"city.{sprite}"
        self.firstAnimFrame = self.lastAnimFrame = 0


city_objects = {}
for name, (sprite, width, cost, health, power) in buildings.items():
    city_objects[name] = partial(CityBuilding, sprite, width, health, power)
    city_objects[f"city.{sprite}"] = partial(CitySprite, sprite)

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
