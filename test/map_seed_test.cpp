#include <eastwood/DuneMapSeed.h>

#include <algorithm>
#include <array>
#include <barrier>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <iterator>
#include <set>

namespace {
struct SeedFixture {
    uint32_t seed;
    uint64_t hash;
};

// Generated with Doon Lunacy 10d90148 before removing createMapWithSeed.
// All 48 distinct seeds from 66 Dune II campaign scenarios, plus edge cases.
constexpr SeedFixture fixtures[] = {
    {0u, 0xc688782853d244c0ull},
    {1u, 0xa16f642b5e515776ull},
    {5u, 0x2cc46902a71d63c3ull},
    {12u, 0x0ea5f6164c9bfbf0ull},
    {16u, 0xcb02492f2d493882ull},
    {24u, 0x6834b482040263f0ull},
    {27u, 0xd62d85b0b5e0cf30ull},
    {33u, 0x348d754093f8d09eull},
    {42u, 0x2ff5ed1501bd8fc9ull},
    {53u, 0x2e0a801c53b3042cull},
    {57u, 0x49b623b2b01934d0ull},
    {59u, 0x434158143d6d8533ull},
    {62u, 0x3139bef9bd3c33d4ull},
    {89u, 0x3677cd2e98946432ull},
    {103u, 0xf572ad0bb83be101ull},
    {106u, 0xe221e127271f2febull},
    {113u, 0xc4445d9409a0f371ull},
    {117u, 0xcc4435f9477ab319ull},
    {122u, 0x626c81626373982eull},
    {123u, 0x7fd8606fac0af004ull},
    {157u, 0xaaf40df5eb2ed26dull},
    {173u, 0x969052253a0915cdull},
    {182u, 0x6ec38833464b7b09ull},
    {203u, 0xdd59afb1da91a608ull},
    {207u, 0x5dd106984e622b57ull},
    {223u, 0x98ae13d20ead73e8ull},
    {233u, 0x97373862b57b290bull},
    {268u, 0xfedee6dec64df728ull},
    {269u, 0x4dfbb6aaa4825873ull},
    {298u, 0x47714b31e47723caull},
    {305u, 0x0c9240417ab7a94dull},
    {332u, 0xcc20e35b92fa47fbull},
    {353u, 0x96c24a6b69bd58d8ull},
    {355u, 0x9c446ee438015133ull},
    {367u, 0xabdc53fbd6d2b7c6ull},
    {392u, 0x79716008c5c0b0cdull},
    {500u, 0x269f298822fa33cbull},
    {501u, 0x8f4cba16dc1fdfd0ull},
    {504u, 0xdc23faf21484230bull},
    {552u, 0x3e36bf17810c7b2dull},
    {563u, 0xc815b586a3ed7032ull},
    {582u, 0x39b7615dab2cc5ffull},
    {604u, 0x807e7093a30a260dull},
    {717u, 0xfcf58a89b316b06aull},
    {723u, 0x01ebf09fee811557ull},
    {1498u, 0x07796f30573e92dcull},
    {2106u, 0x211f9c2141a029f8ull},
    {2437u, 0xcca5052a821120c9ull},
    {2620u, 0xcbce17822d25e061ull},
    {2674u, 0xd00707df7670b402ull},
    {3161u, 0xb80f1cf9dcceee38ull},
    {65535u, 0x59d9b5f883cf7dddull},
    {65536u, 0xa9e9c0922c4eb87bull},
    {16777215u, 0xc688782853d244c0ull},
    {16777216u, 0xc688782853d244c0ull},
    {2147483647u, 0xc688782853d244c0ull},
    {2147483648u, 0xc688782853d244c0ull},
    {4294967295u, 0xc688782853d244c0ull},
};

bool checkMap(SeedFixture fixture)
{
    uint64_t hash = 14695981039346656037ull;
    // Mix each complete tile word in row order, including the variant bits.
    for (uint16_t tile : eastwood::generateDune2Map(fixture.seed))
        hash = (hash ^ tile) * 1099511628211ull;

    if (hash == fixture.hash)
        return true;
    std::fprintf(stderr, "Tile mismatch for seed %u\n", fixture.seed);
    return false;
}
}

int main()
{
    for (const auto& fixture : fixtures)
        if (!checkMap(fixture))
            return 1;

    std::srand(1729);
    for (int i = 0; i < 32; ++i)
        static_cast<void>(std::rand());

    // Run each seed concurrently with itself and with other seeds.
    std::array<std::future<bool>, 4> workers;
    std::barrier start(workers.size());
    for (std::size_t worker = 0; worker < workers.size(); ++worker) {
        workers[worker] = std::async(std::launch::async, [worker, &start] {
            bool ok = true;
            for (std::size_t i = 0; i < std::size(fixtures); ++i) {
                start.arrive_and_wait();
                ok &= checkMap(fixtures[i]);
                start.arrive_and_wait();
                ok &= checkMap(fixtures[(i + worker) % std::size(fixtures)]);
            }
            return ok;
        });
    }
    for (auto& worker : workers)
        if (!worker.get())
            return 1;

    // Verify 64x64 dimensions, determinism, tile variety, and seed differentiation.
    for (uint32_t seed : {0u, 42u, 3161u, 65535u}) {
        const auto first = eastwood::generateDune2Map(seed);
        const auto second = eastwood::generateDune2Map(seed);
        if (first.size() != 64u * 64u || first != second) {
            std::fprintf(stderr, "Map size or determinism failure for seed %u\n", seed);
            return 1;
        }
        std::set<uint16_t> uniqueTiles(first.begin(), first.end());
        if (uniqueTiles.size() < 4) {
            std::fprintf(stderr, "Insufficient tile variety for seed %u\n", seed);
            return 1;
        }
    }
    if (eastwood::generateDune2Map(1u) == eastwood::generateDune2Map(5u) ||
        eastwood::generateDune2Map(42u) == eastwood::generateDune2Map(53u) ||
        eastwood::generateDune2Map(65535u) == eastwood::generateDune2Map(65536u)) {
        std::fprintf(stderr, "Distinct seeds produced identical maps\n");
        return 1;
    }
}
