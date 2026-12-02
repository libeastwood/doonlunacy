#include "CockpitGeometry.h"

#include "MentatSilhouette.h"
#include "objects/WeaponClass.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>

namespace CockpitGeometry {
namespace {
constexpr int resolution = 40;

Silhouette extrude(const Image& art, int frameWidth, bool upright, bool building, bool projectile)
{
    Silhouette result;
    const int width = std::min<int>(art.getSize().x, frameWidth);
    const int height = art.getSize().y;
    int left = width, top = height, right = -1, bottom = -1;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (art.getPixel(UPoint(x,y))) {
                left = std::min(left,x);
                top = std::min(top,y);
                right = std::max(right,x);
                bottom = std::max(bottom,y);
            }
    if (left > right) return result;
    const int artWidth = right - left + 1;
    const int artHeight = bottom - top + 1;
    const int step = (std::max(artWidth,artHeight) + resolution - 1) / resolution;
    const int columns = (artWidth + step - 1) / step;
    const int rows = (artHeight + step - 1) / step;
    std::vector<uint8_t> mask(columns * rows);

    // Take the nearest opaque pixel to the center of each cell. Thin barrels
    // and antennae survive downsampling even when the center pixel is clear.
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < columns; ++x) {
            int nearest = std::numeric_limits<int>::max();
            for (int dy = 0; dy < step && y*step+dy < artHeight; ++dy)
                for (int dx = 0; dx < step && x*step+dx < artWidth; ++dx) {
                    const auto color = art.getPixel(UPoint(left+x*step+dx,top+y*step+dy));
                    const int distance = std::abs(dx-step/2) + std::abs(dy-step/2);
                    if (color && distance < nearest) {
                        nearest = distance;
                        mask[y*columns+x] = color;
                    }
                }
        }

    const auto palette = art.getPalette();
    const auto indexAt = [&](int x, int y) {
        return x >= 0 && x < columns && y >= 0 && y < rows ? mask[y*columns+x] : uint8_t{};
    };
    const auto point = [&](int x, int y, float depth) {
        const float u = float(std::min(x*step,artWidth)) / artWidth;
        const float v = float(std::min(y*step,artHeight)) / artHeight;
        // This rotation preserves the winding when mapping a side profile
        // into an overhead sprite's horizontal plane.
        return upright ? Vertex{u-.5f,1.f-v,depth-.5f} : Vertex{u-.5f,depth,v-.5f};
    };
    const auto quad = [&](Vertex a, Vertex b, Vertex c, Vertex d, uint8_t index) {
        const auto rgb = palette[index];
        const Color color{rgb.r,rgb.g,rgb.b};
        result.triangles.push_back({{a,b,c},color});
        result.triangles.push_back({{a,c,d},color});
    };
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < columns; ++x) {
            const auto color = indexAt(x,y);
            if (!color) continue;
            if (indexAt(x-1,y) != color) {
                int end = x + 1;
                while (indexAt(end,y) == color) ++end;
                quad(point(x,y,0),point(end,y,0),point(end,y+1,0),point(x,y+1,0),color);
                quad(point(x,y,1),point(x,y+1,1),point(end,y+1,1),point(end,y,1),color);
            }
            const auto a = point(x,y,0), b = point(x+1,y,0);
            const auto c = point(x+1,y+1,0), d = point(x,y+1,0);
            const auto e = point(x,y,1), f = point(x+1,y,1);
            const auto g = point(x+1,y+1,1), h = point(x,y+1,1);
            if (!indexAt(x,y-1)) quad(a,e,f,b,color);
            if (!indexAt(x+1,y)) quad(b,f,g,c,color);
            if (!indexAt(x,y+1)) quad(c,g,h,d,color);
            if (!indexAt(x-1,y)) quad(d,h,e,a,color);
        }

    const float ratio = float(artHeight) / artWidth;
    if (upright)
        result.scale = {1.f, std::clamp(ratio,.18f,1.35f), building ? .8f : .5f};
    else if (projectile) {
        const float span = std::max(1.4f,float(artWidth)) / BLOCKSIZE;
        result.scale = {span, std::clamp(ratio*.55f,.22f,1.f)*span, ratio*span};
    } else
        result.scale = {1.f, building ? .34f : .38f, std::clamp(ratio,.3f,1.6f)};
    return result;
}
}

bool hasAuthoredModel(const ObjectClass& object)
{
    const auto& name = object.getObjectName();
    return name == "Trike" || name == "Raider" || name == "Raider Trike" ||
           name == "Harvester" || name == "Windtrap" || name == "Refinery";
}

int spriteFrameWidth(const ObjectClass& object)
{
    const auto& name = object.getObjectName();
    const auto size = object.baseSpriteSheet().getSize();
    if (object.hasAttribute(OBJECT_WEAPON)) return std::min(size.x,size.y);
    if (name == "Harvester" || name == "MCV") return size.x/8;
    return std::min<int>(size.x,object.getSize().x);
}

float heading(const ObjectClass& object)
{
    if (const auto* shot = dynamic_cast<const WeaponClass*>(&object))
        return shot->travelHeading();
    return object.hasAttribute(OBJECT_UNIT) ? -object.facingOctant() * float(M_PI/4) : 0.f;
}

float lift(const ObjectClass& object)
{
    if (const auto* shot = dynamic_cast<const WeaponClass*>(&object))
        return shot->flightHeight();
    return object.hasAttribute(OBJECT_AIRUNIT) ? AircraftHeightInTiles : 0.f;
}

const Silhouette& silhouette(const ObjectClass& object)
{
    const auto& name = object.getObjectName();
    const auto& sheet = object.baseSpriteSheet();
    const auto width = spriteFrameWidth(object);
    static std::map<std::tuple<std::string,int,int,int>,Silhouette> cache;
    auto [entry, fresh] = cache.try_emplace(std::tuple{name,object.getOwner().getHouse(),width,sheet.getSize().y});
    if (fresh) {
        const bool building = object.hasAttribute(OBJECT_STRUCTURE);
        if (auto art = mentatSilhouette(name))
            entry->second = extrude(*art,art->getSize().x,true,building,false);
        else
            entry->second = extrude(sheet,width,false,building,object.hasAttribute(OBJECT_WEAPON));
    }
    return entry->second;
}
}
