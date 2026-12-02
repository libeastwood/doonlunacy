#pragma once

#include <array>
#include <cstdint>
#include <vector>

class ObjectClass;

namespace CockpitGeometry {
struct Vertex { float x, y, z; };
struct Color { uint8_t r, g, b; };
struct UV { float u, v; };
struct Triangle {
    Vertex points[3];
    Color color;
    UV uv[3]{};
};
struct Skin {
    int width = 0;
    int height = 0;
    std::array<Color,256> palette{};
    std::vector<uint8_t> pixels;
};

struct Silhouette {
    std::vector<Triangle> triangles;
    Skin skin;
    // The mesh uses one unit of width, height and depth before scaling.
    Vertex scale{1.f, 1.f, 1.f};
};

bool hasAuthoredModel(const ObjectClass& object);
int spriteFrameWidth(const ObjectClass& object);
float heading(const ObjectClass& object);
float lift(const ObjectClass& object);
const Silhouette& silhouette(const ObjectClass& object);
}
