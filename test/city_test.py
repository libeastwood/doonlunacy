import unittest

from city import City, RES, COM, IND, demand_valves, perimeter, trip


class CityRules(unittest.TestCase):
    def setUp(self):
        self.structures = [(1, "Const Yard", 0, 2, 2, 0), (2, "Windtrap", 0, 2, 4, -100),
                           (3, RES, 0, 4, 2, 0), (4, COM, 0, 8, 2, 0), (5, IND, 0, 12, 2, 0)]
        self.roads = [(x, 4) for x in range(4, 14)]

    def test_route(self):
        route = trip(set(self.roads), perimeter(4, 2), set(perimeter(12, 2)))
        self.assertEqual(route[0], (5, 4))
        self.assertEqual(route[-1], (12, 4))
        self.assertFalse(trip(set(self.roads) - {(8, 4)}, perimeter(4, 2), set(perimeter(12, 2))))

    def test_house_accounts(self):
        city = City()
        total = 0
        for day in range(96):
            total += city.advance(self.structures, self.roads)[0][0]
        self.assertGreater(total, 0)
        self.assertGreater(city.budgets[0].population, 0)
        self.assertGreater(sum(city.traffic.values()), 0)
        self.assertEqual(city.budgets[0].capacity, 1000)
        city.set_tax(1, 20)
        self.assertEqual(city.budgets[0].rate, 7)
        for day in range(96):
            city.advance(self.structures[2:], self.roads)
        self.assertEqual(city.budgets[0].population, 0)
        self.assertEqual(city.budgets[0].capacity, 0)
        city.advance([])
        self.assertFalse(city.levels)
        self.assertFalse(city.environment)

    def test_demand(self):
        base = ((0, 0, 0), (0, 0, 0), (0, 0, 0))
        self.assertEqual(demand_valves(*base, 7, {})[0], (12, -437, 0))
        self.assertEqual(demand_valves(*base, 20, {})[0], (-588, -1037, -600))
        large = ((560, 120, 80), (560, 120, 80), (2000, 1500, 1500))
        capped, needs = demand_valves(*large, 7, {})
        self.assertEqual(capped, (0, 0, 0))
        self.assertEqual(needs, ("Stadium", "Airport", "Star Port"))
        values, needs = demand_valves(*large, 7, dict.fromkeys(needs, 1))
        self.assertFalse(needs)
        self.assertTrue(all(value > 0 for value in values))

    def test_goals(self):
        city = City()
        city.goals = {"Credits": 100, "MaxCrime": 63}
        city.check_goals(1, 100, 31)
        self.assertFalse(city.won)
        city.budgets[1].samples = 1
        city.check_goals(1, 100, 25)
        city.check_goals(1, 99, 1)
        city.check_goals(1, 100, 29)
        self.assertFalse(city.won)
        city.check_goals(1, 100, 1)
        self.assertTrue(city.won)


if __name__ == "__main__":
    unittest.main()
