"""City rules for Doon Lunacy. Building positions and IDs come from the live RTS map."""

from collections import defaultdict, deque
from dataclasses import dataclass

# From DuneCity 1.0.880, config/ObjectData.ini.default and dunecity/CityEffects.h.
# Each entry gives the sprite, footprint in tiles, cost, health, and power demand.
buildings = {
    "Residential Zone": ("residential", 2, 100, 200, 0),
    "Commercial Zone": ("commercial", 2, 100, 200, 0),
    "Industrial Zone": ("industrial", 2, 100, 200, 0),
    "Park": ("park", 1, 10, 50, 0),
    "Police Station": ("police", 2, 500, 400, 20),
    "Nuclear Plant": ("nuclear", 2, 2000, 750, -2000),
    "Stadium": ("stadium", 2, 3000, 500, 30),
    "Airport": ("airport", 2, 5000, 500, 40),
}

RES, COM, IND = "Residential Zone", "Commercial Zone", "Industrial Zone"
YEAR_DAYS = 48
DAY_SECONDS = 2.5
commercial_pop = (0, 1, 3, 5)
industrial_pop = (0, 1, 3, 4)
power_load = {RES: (0, 3, 7, 12), COM: (0, 5, 11, 18), IND: (0, 7, 14, 24)}

@dataclass
class Budget:
    rate: int = 7
    police: int = 100
    residents: int = 0
    commerce: int = 0
    industry: int = 0
    tax: int = 0
    expenses: int = 0
    remainder: int = 0
    capacity: int = 0
    land_value: int = 0
    crime: int = 0
    pollution: int = 0
    samples: int = 0

    @property
    def population(self):
        return 20 * (self.residents + self.commerce + self.industry)


def perimeter(x, y):
    # The three zone types occupy a 2x2 plot; a corner is not a road entrance.
    return ((x, y-1), (x+1, y-1), (x+2, y), (x+2, y+1),
            (x+1, y+2), (x, y+2), (x-1, y+1), (x-1, y))


def trip(roads, entries, destinations):
    """Bounded shortest route between a zone entrance and a destination entrance."""
    starts = [p for p in entries if p in roads]
    if not starts or not destinations:
        return []
    seen = dict.fromkeys(starts)
    queue = deque((p, 0) for p in starts)
    while queue:
        p, distance = queue.popleft()
        if p in destinations:
            route = []
            while p is not None:
                route.append(p)
                p = seen[p]
            return route[::-1]
        if distance < 30:
            x, y = p
            for neighbor in ((x, y-1), (x+1, y), (x, y+1), (x-1, y)):
                if neighbor in roads and neighbor not in seen:
                    seen[neighbor] = p
                    queue.append((neighbor, distance+1))
    return []


def residential_density(pop):
    if pop <= 8:
        return 0
    return 1 if pop == 16 else 2 if pop < 40 else 3


class City:
    def __init__(self):
        self.day = 0
        self.budgets = defaultdict(Budget)
        self.levels = {}
        self.environment = {}
        self.traffic = {}
        self.goals = {}
        self.hold_seconds = 30
        self.held = 0.0
        self.won = False

    def set_tax(self, house, rate):
        self.budgets[house].rate = max(0, min(20, rate))

    def set_police(self, house, funding):
        self.budgets[house].police = max(0, min(100, funding))

    def advance(self, structures, roads=()):
        """Run one city day and return each house's (net credits, storage ceiling)."""
        self.day += 1
        by_house = defaultdict(list)
        zones = set()
        for obj, kind, house, x, y, power in structures:
            by_house[house].append((obj, kind, x, y, power))
            if kind in power_load:
                zones.add(obj)
        self.levels = {obj: self.levels.get(obj, 0) for obj in zones}
        self.environment.clear()
        road_set = set(roads)
        self.traffic = {p: load-8 for p, load in self.traffic.items() if load > 8 and p in road_set}
        return {house: self._house_day(self.budgets[house], by_house[house], road_set)
                for house in sorted(by_house.keys() | self.budgets.keys())}

    def _house_day(self, budget, structures, roads):
        zones = [entry for entry in structures if entry[1] in power_load]
        supply = sum(-power for _, _, _, _, power in structures if power < 0)
        demand = sum(power for _, _, _, _, power in structures if power > 0)
        for obj, kind, _, _, _ in zones:
            level = self.levels[obj]
            density = residential_density(level) if kind == RES else level
            demand += power_load[kind][density]
        powered = supply > 0 and supply >= demand
        counts = defaultdict(int)
        for _, kind, _, _, _ in structures:
            counts[kind] += 1

        previous = self.levels.copy()
        destinations = defaultdict(set)
        for _, kind, x, y, _ in zones:
            destinations[kind].update(perimeter(x, y))
        destination_kind = {RES: COM, COM: IND, IND: RES}
        residents = commerce = industry = land_total = crime_total = pollution_total = 0
        for obj, kind, x, y, _ in zones:
            nearby = [(other, abs(x-ox) + abs(y-oy)) for _, other, ox, oy, _ in structures]
            pollution = min(250, sum(max(0, 5-dist) * 6 for other, dist in nearby if other == IND))
            route = trip(roads, perimeter(x,y), destinations[destination_kind[kind]])
            for tile in route[2::2]:
                self.traffic[tile] = min(240, self.traffic.get(tile, 0) + 22)
            parks = sum(15 for other, dist in nearby if other == "Park" and dist <= 5)
            land = min(250, max(1, 128 + parks - pollution))
            local_pop = sum(previous.get(n, 0) for n, _, ox, oy, _ in structures
                            if abs(x-ox) + abs(y-oy) <= 5)
            coverage = sum(max(0, 23-dist) * budget.police // 23 for other, dist in nearby
                           if other == "Police Station" and powered)
            crime = max(0, min(250, min(300, 128-land+local_pop) - coverage))
            self.environment[obj] = (land, pollution, crime, int(powered), local_pop)
            level = self.levels[obj]
            if (self.day + obj) % (2 if route else 4) == 0:
                if not powered or budget.rate >= 18 or crime >= 192:
                    level = max(0, level - (8 if kind == RES and level >= 16 else 1))
                elif kind == RES:
                    if level < 8:
                        level += 1
                    elif local_pop >= 8 and (counts[COM] or counts[IND]):
                        level = min(40, level + 8)
                elif counts[RES]:
                    level = min(3, level + 1)
                self.levels[obj] = level
            land_total += land
            crime_total += crime
            pollution_total += pollution
            if kind == RES:
                residents += level
            elif kind == COM:
                commerce += commercial_pop[level]
            else:
                industry += industrial_pop[level]

        budget.residents, budget.commerce, budget.industry = residents, commerce, industry
        budget.samples = len(zones)
        count = max(1, budget.samples)
        budget.land_value = land_total // count
        budget.crime = crime_total // count
        budget.pollution = pollution_total // count
        eighths = 2 * (residents + 8 * (commerce + industry))
        budget.tax = eighths * budget.land_value * budget.rate * 14 // (8 * 120 * 10)
        budget.expenses = counts["Police Station"] * 100 * budget.police // 100
        budget.capacity = (counts["Const Yard"] * 1000 + counts["Refinery"] * 2000 +
                           counts["Spice Silo"] * 1000)
        total = budget.remainder + budget.tax - budget.expenses
        credits = abs(total) // YEAR_DAYS * (1 if total >= 0 else -1)
        budget.remainder = total - credits * YEAR_DAYS
        return credits, budget.capacity

    @staticmethod
    def next_building(counts):
        for name in ("Windtrap", "Refinery", RES, COM, IND, "Light Fctry"):
            if not counts.get(name, 0):
                return name
        zones = sum(counts.get(name, 0) for name in (RES, COM, IND))
        if counts.get("Windtrap", 0) * 5 < zones:
            return "Windtrap"
        if not counts.get("Police Station", 0) and zones >= 6:
            return "Police Station"
        return min((RES, COM, IND), key=lambda name: counts.get(name, 0) / (2 if name == RES else 1))

    def check_goals(self, house, credits, seconds):
        if not self.goals or self.won:
            return
        b = self.budgets[house]
        passed = {
            "Population": b.population >= self.goals.get("Population", 0),
            "Credits": credits >= self.goals.get("Credits", 0),
            "MaxCrime": b.samples and b.crime <= self.goals.get("MaxCrime", 250),
            "MaxPollution": b.samples and b.pollution <= self.goals.get("MaxPollution", 250),
            "MinLandValue": b.samples and b.land_value >= self.goals.get("MinLandValue", 0),
        }
        if all(passed[key] for key in self.goals):
            self.held += seconds
            self.won = self.held >= self.hold_seconds
        else:
            self.held = 0

    def sprite_frame(self, obj, kind):
        level = self.levels.get(obj, 0)
        return residential_density(level) if kind == RES else level

    def caption(self, house):
        b = self.budgets[house]
        return f"Year {1 + self.day // YEAR_DAYS}  Pop {b.population}  Tax {b.rate}%"
