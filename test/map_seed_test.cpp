#include "MapSeed.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
struct SeedFixture {
    uint32_t seed;
    uint64_t terrainHash;
};

uint64_t terrainHash(uint32_t seed)
{
    std::array<uint16_t, 64 * 64> tiles{};
    createMapWithSeed(seed, tiles.data());
    uint64_t hash = 14695981039346656037ull;
    for (uint16_t tile : tiles) {
        // Hash terrain types in row order, ignoring decorative tile variants.
        hash = (hash ^ (tile >> 4)) * 1099511628211ull;
    }
    return hash;
}
}

int main()
{
    // Reference terrain from Dune Legacy's map generator for the opening
    // missions of Atreides, Ordos and Harkonnen in Dune II 1.07 EU.
    constexpr SeedFixture missions[] = {
        {353, 0x09b9fe29fa0e3f6eull},
        {1498, 0x3a1055cf5b39bcb5ull},
        {332, 0xe0aa8e819e22f02full},
    };
    for (const auto& mission : missions) {
        if (terrainHash(mission.seed) != mission.terrainHash) {
            std::fprintf(stderr, "Terrain differs for seed %u\n", mission.seed);
            return 1;
        }
    }

    std::srand(1729);
    for (int i = 0; i < 32; ++i)
        static_cast<void>(std::rand());
    if (terrainHash(missions[0].seed) != missions[0].terrainHash) {
        std::fputs("Unrelated randomness changed seeded terrain\n", stderr);
        return 1;
    }
}
