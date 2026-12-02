#pragma once

#include <cstdint>
#include <vector>

class ObjectClass;

namespace CockpitGeometry {
struct Vertex { float x, y, z; };
struct Color { uint8_t r, g, b; };
struct Triangle { Vertex points[3]; Color color; };

struct Silhouette {
    std::vector<Triangle> triangles;
    // The mesh uses one unit of width, height and depth before scaling.
    Vertex scale{1.f, 1.f, 1.f};
};

bool hasAuthoredModel(const ObjectClass& object);
int spriteFrameWidth(const ObjectClass& object);
float heading(const ObjectClass& object);
float lift(const ObjectClass& object);
const Silhouette& silhouette(const ObjectClass& object);
}
