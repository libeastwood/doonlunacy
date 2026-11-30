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
construction += [("Road", 10), ("Windtrap", 300), ("Refinery", 400), ("Spice Silo", 150),
                 ("Barracks", 300), ("Light Fctry", 400), ("Heavy Fctry", 600)]
