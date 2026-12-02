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

Skin makeSkin(const Image& art, int left, int top, int width, int height)
{
    Skin skin;
    skin.width = width;
    skin.height = height;
    const auto palette = art.getPalette();
    for (size_t i = 0; i < std::min(skin.palette.size(),static_cast<size_t>(palette.size())); ++i) {
        const auto color = palette[i];
        skin.palette[i] = {color.r,color.g,color.b};
    }
    skin.pixels.resize(width*height);
    std::vector<int> frontier;
    frontier.reserve(skin.pixels.size());
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const int offset = y*width+x;
            if ((skin.pixels[offset] = art.getPixel(UPoint(left+x,top+y))) != 0)
                frontier.push_back(offset);
        }

    // Extend colors into the mask without adding geometry. This keeps coarse
    // silhouette edges and texture filtering from pulling in black pixels.
    for (size_t i = 0; i < frontier.size(); ++i) {
        const int offset = frontier[i];
        const int x = offset%width, y = offset/width;
        const auto fill = [&](int neighbor) {
            if (skin.pixels[neighbor] == 0) {
                skin.pixels[neighbor] = skin.pixels[offset];
                frontier.push_back(neighbor);
            }
        };
        if (x > 0) fill(offset-1);
        if (x+1 < width) fill(offset+1);
        if (y > 0) fill(offset-width);
        if (y+1 < height) fill(offset+width);
    }
    return skin;
}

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
    result.skin = makeSkin(art,left,top,artWidth,artHeight);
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

    const auto indexAt = [&](int x, int y) {
        return x >= 0 && x < columns && y >= 0 && y < rows ? mask[y*columns+x] : uint8_t{};
    };
    const auto uv = [&](int x, int y) -> UV {
        return {float(std::min(x*step,artWidth))/artWidth,
                float(std::min(y*step,artHeight))/artHeight};
    };
    struct Corner { Vertex point; UV uv; };
    const auto corner = [&](int x, int y, float depth) -> Corner {
        const auto [u,v] = uv(x,y);
        // Rotate the side profile into the horizontal plane for overhead art.
        const Vertex point = upright ? Vertex{u-.5f,1.f-v,depth-.5f} : Vertex{u-.5f,depth,v-.5f};
        return {point,{u,v}};
    };
    const auto quad = [&](Corner a, Corner b, Corner c, Corner d, uint8_t index) {
        const auto color = result.skin.palette[index];
        result.triangles.push_back({{a.point,b.point,c.point},color,{a.uv,b.uv,c.uv}});
        result.triangles.push_back({{a.point,c.point,d.point},color,{a.uv,c.uv,d.uv}});
    };
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < columns; ++x) {
            const auto color = indexAt(x,y);
            if (!color) continue;
            if (indexAt(x-1,y) != color) {
                int end = x + 1;
                while (indexAt(end,y) == color) ++end;
                quad(corner(x,y,0),corner(end,y,0),corner(end,y+1,0),corner(x,y+1,0),color);
                quad(corner(x,y,1),corner(x,y+1,1),corner(end,y+1,1),corner(end,y,1),color);
            }
            const auto a = corner(x,y,0), b = corner(x+1,y,0);
            const auto c = corner(x+1,y+1,0), d = corner(x,y+1,0);
            const auto e = corner(x,y,1), f = corner(x+1,y,1);
            const auto g = corner(x+1,y+1,1), h = corner(x,y+1,1);
            const auto edge = [&](Corner a, Corner b, Corner c, Corner d, UV inset) {
                a.uv.u += inset.u; a.uv.v += inset.v;
                b.uv.u += inset.u; b.uv.v += inset.v;
                c.uv.u += inset.u; c.uv.v += inset.v;
                d.uv.u += inset.u; d.uv.v += inset.v;
                quad(a,b,c,d,color);
            };
            const float insetU = (b.uv.u-a.uv.u)*.5f;
            const float insetV = (d.uv.v-a.uv.v)*.5f;
            if (!indexAt(x,y-1)) edge(a,e,f,b,{0,insetV});
            if (!indexAt(x+1,y)) edge(b,f,g,c,{-insetU,0});
            if (!indexAt(x,y+1)) edge(c,g,h,d,{0,-insetV});
            if (!indexAt(x-1,y)) edge(d,h,e,a,{insetU,0});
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
