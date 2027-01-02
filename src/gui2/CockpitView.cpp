#include "gui2/CockpitView.h"

#include "FontManager.h"
#include "CockpitGeometry.h"
#include "GameData.h"
#include "GameMan.h"
#include "Gfx.h"
#include "MapClass.h"
#include "objects/UnitClass.h"
#include "objects/Harvester.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace {
using CockpitGeometry::Color;
using CockpitGeometry::Triangle;
using CockpitGeometry::Skin;
using CockpitGeometry::UV;
using CockpitGeometry::Vertex;
#include "MentatMeshes.inc"

constexpr float groundEyeHeight = .29f; // Tile widths above the sand.
constexpr float nearPlane = .065f;
constexpr float viewDistance = 24.f;

struct RasterVertex { Vertex point; UV uv; };

RasterVertex mix(RasterVertex a, RasterVertex b, float t)
{
    return {{std::lerp(a.point.x,b.point.x,t), std::lerp(a.point.y,b.point.y,t),
             std::lerp(a.point.z,b.point.z,t)},
            {std::lerp(a.uv.u,b.uv.u,t), std::lerp(a.uv.v,b.uv.v,t)}};
}

using PaletteRow = std::array<int16_t,256>;
struct FacePaint {
    const Skin* skin;
    PaletteRow* colors;
    float light;
    uint8_t flat;
};

class CockpitFrame {
public:
    CockpitFrame(int width, int height, const UnitClass& unit, float heading, SDL_Surface* surface)
        : w(width), h(height), horizon(h*.43f), focal(w*.76f),
          originX(float(unit.getRealPosition().x)/BLOCKSIZE), originZ(float(unit.getRealPosition().y)/BLOCKSIZE),
          forwardX(std::cos(heading)), forwardZ(std::sin(heading)),
          eyeHeight(groundEyeHeight + (unit.hasAttribute(OBJECT_AIRUNIT) ? AircraftHeightInTiles : 0)),
          palette(surface),
          pixels(w*h), depth(w*h)
    {}

    void ground(MapClass& map, int player)
    {
        const auto atlas = DataCache::Instance()->getGameData("ObjPic_AllTerrain")->getImage();
        const uint8_t sky = SDL_MapSurfaceRGB(palette, 125, 156, 173);
        const uint8_t haze = SDL_MapSurfaceRGB(palette, 195, 171, 131);
        for (int y = 0; y < h; ++y) {
            const float below = y+.5f-horizon;
            const float distance = below > 0 ? eyeHeight*focal/below : viewDistance+1;
            if (distance > viewDistance) {
                std::fill_n(pixels.begin()+y*w, w, y < horizon-h*.04f ? sky : haze);
                continue;
            }
            for (int x = 0; x < w; ++x) {
                const float lateral = (x+.5f-w*.5f)*distance/focal;
                const float wx = originX + forwardX*distance - forwardZ*lateral;
                const float wz = originZ + forwardZ*distance + forwardX*lateral;
                uint8_t color = COLOUR_DARKGREY;
                if (wx >= 0 && wz >= 0 && wx < map.w && wz < map.h) {
                    auto* tile = map.getCell(SPoint(static_cast<int16_t>(wx), static_cast<int16_t>(wz)));
                    if (tile->isExplored(player)) {
                        const int u = int(wx*BLOCKSIZE) % BLOCKSIZE, v = int(wz*BLOCKSIZE) % BLOCKSIZE;
                        color = atlas->getPixel(UPoint(static_cast<uint16_t>(tile->getTile()*BLOCKSIZE+u), static_cast<uint16_t>(v)));
                        if (tile->roadOwner() >= 0 && (std::abs(u-8)<3 || std::abs(v-8)<3))
                            color = COLOUR_DARKGREY;
                    }
                }
                pixels[y*w+x] = color;
                depth[y*w+x] = 1.f/distance;
            }
        }
    }

    void model(std::span<const Triangle> mesh, float x, float z, Vertex scale, float yaw,
               float lift = 0, const Skin* skin = nullptr)
    {
        const float dx = x-originX, dz = z-originZ;
        const float distance = dx*forwardX+dz*forwardZ;
        const float radius = std::max(scale.x,scale.z);
        if (distance < -radius || distance > viewDistance ||
            std::abs(dz*forwardX-dx*forwardZ) > distance*w/(2*focal)+radius*2)
            return;
        const float cs = std::cos(yaw), sn = std::sin(yaw);
        constexpr int shadeLevels = 16;
        std::array<PaletteRow,shadeLevels> shadedColors;
        if (skin)
            for (auto& level : shadedColors) level.fill(-1);
        for (const auto& face : mesh) {
            RasterVertex view[3];
            Vertex world[3];
            for (int i=0; i<3; ++i) {
                auto p = face.points[i];
                const float px = p.x*scale.x, pz = p.z*scale.z;
                world[i] = {dx+px*cs-pz*sn, p.y*scale.y+lift-eyeHeight, dz+px*sn+pz*cs};
                auto q = world[i];
                view[i] = {{-q.x*forwardZ+q.z*forwardX, q.y, q.x*forwardX+q.z*forwardZ},face.uv[i]};
            }
            const auto a = world[0], b = world[1], c = world[2];
            const float nx=(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y);
            const float ny=(b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z);
            const float nz=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
            if (nx*a.x+ny*a.y+nz*a.z >= 0) continue;
            const float len = std::sqrt(nx*nx+ny*ny+nz*nz);
            const float lighting = std::clamp((ny*.84f-nx*.48f-nz*.25f)/len,0.f,1.f);
            FacePaint paint{skin,nullptr,.65f+.35f*lighting,0};
            if (skin) {
                const int shade = std::lround(lighting*(shadeLevels-1));
                paint.colors = &shadedColors[shade];
                paint.light = .65f+.35f*shade/(shadeLevels-1);
            } else {
                paint.flat = SDL_MapSurfaceRGB(palette, face.color.r*paint.light,
                                                face.color.g*paint.light, face.color.b*paint.light);
            }
            RasterVertex polygon[4];
            int count = 0;
            for (int i=0; i<3; ++i) {
                const auto p = view[(i+2)%3], q = view[i];
                if ((p.point.z < nearPlane) != (q.point.z < nearPlane))
                    polygon[count++] = mix(p,q,(nearPlane-p.point.z)/(q.point.z-p.point.z));
                if (q.point.z >= nearPlane) polygon[count++] = q;
            }
            for (int i=0; i<count; ++i) {
                auto& [p,uv] = polygon[i];
                p.z = 1.f/p.z;
                p.x = w*.5f + focal*p.x*p.z;
                p.y = horizon - focal*p.y*p.z;
                uv.u *= p.z;
                uv.v *= p.z;
            }
            for (int i=2; i<count; ++i)
                raster(polygon[0], polygon[i-1], polygon[i], paint);
        }
    }

    void present(Image& dest, const Rect& view)
    {
        auto* surface = dest.getSurface();
        SDL_Rect clip;
        SDL_GetSurfaceClipRect(surface, &clip);
        SDL_Rect bounds;
        if (!SDL_GetRectIntersection(&clip,&view,&bounds)) return;
        const uint8_t* source = pixels.data();
        int width = w, height = h, pitch = w;
#ifdef HAVE_EASTWOOD_ART_SCALERS
        eastwood::Surface doubled;
        if (view.w >= 2*w && view.h >= 2*h) {
            eastwood::Surface indexed(w,h,8,dest.getPalette());
            for (int y=0; y<h; ++y)
                std::copy_n(pixels.data()+y*w,w,static_cast<uint8_t*>(indexed)+y*indexed.pitch());
            if (indexed.scalePrecondition(eastwood::Mmpx2X)) {
                doubled = indexed.getScaled(eastwood::Mmpx2X);
                source = static_cast<uint8_t*>(doubled);
                width = doubled.width();
                height = doubled.height();
                pitch = doubled.pitch();
            }
        }
#endif
        if (!SDL_LockSurface(surface)) return;
        for (int y=bounds.y; y<bounds.y+bounds.h; ++y) {
            auto* out = static_cast<uint8_t*>(surface->pixels) + y*surface->pitch;
            const auto* row = source+((y-view.y)*height/view.h)*pitch;
            for (int x=bounds.x; x<bounds.x+bounds.w; ++x)
                out[x] = row[(x-view.x)*width/view.w];
        }
        SDL_UnlockSurface(surface);
    }

private:
    int w,h;
    float horizon,focal,originX,originZ,forwardX,forwardZ,eyeHeight;
    SDL_Surface* palette;
    std::vector<uint8_t> pixels;
    std::vector<float> depth;

    void raster(RasterVertex first, RasterVertex second, RasterVertex third, FacePaint paint)
    {
        const auto [a,uvA] = first;
        const auto [b,uvB] = second;
        const auto [c,uvC] = third;
        const auto edge = [](Vertex p, Vertex q, float x, float y) {
            return (q.x-p.x)*(y-p.y)-(q.y-p.y)*(x-p.x);
        };
        const float area = edge(a,b,c.x,c.y);
        if (std::abs(area) < .0001f) return;
        const int left = std::max(0,int(std::floor(std::min({a.x,b.x,c.x}))));
        const int right = std::min(w-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
        const int top = std::max(0,int(std::floor(std::min({a.y,b.y,c.y}))));
        const int bottom = std::min(h-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
        for (int y=top; y<=bottom; ++y)
            for (int x=left; x<=right; ++x) {
                const float u=edge(b,c,x+.5f,y+.5f)/area, v=edge(c,a,x+.5f,y+.5f)/area;
                const float t = 1-u-v, reciprocal = u*a.z+v*b.z+t*c.z;
                if (u>=0 && v>=0 && t>=0 && reciprocal>depth[y*w+x]) {
                    depth[y*w+x] = reciprocal;
                    if (!paint.skin) {
                        pixels[y*w+x] = paint.flat;
                        continue;
                    }
                    const auto& skin = *paint.skin;
                    const float textureU = (u*uvA.u+v*uvB.u+t*uvC.u)/reciprocal;
                    const float textureV = (u*uvA.v+v*uvB.v+t*uvC.v)/reciprocal;
                    const int tx = std::clamp(int(textureU*skin.width),0,skin.width-1);
                    const int ty = std::clamp(int(textureV*skin.height),0,skin.height-1);
                    const auto index = skin.pixels[ty*skin.width+tx];
                    auto& color = (*paint.colors)[index];
                    if (color < 0) {
                        const auto rgb = skin.palette[index];
                        color = SDL_MapSurfaceRGB(palette,rgb.r*paint.light,rgb.g*paint.light,rgb.b*paint.light);
                    }
                    pixels[y*w+x] = uint8_t(color);
                }
            }
    }
};

// Simple volumes for scenery without an authored model yet.
void marker(CockpitFrame& frame, float x, float z, Vertex scale, Color color, float lift = 0)
{
    constexpr Vertex vertices[] = {{-.5,0,-.5},{.5,0,-.5},{.5,0,.5},{-.5,0,.5},
                                   {-.35,1,-.35},{.35,1,-.35},{.35,1,.35},{-.35,1,.35}};
    constexpr int faces[][3] = {{0,4,5},{0,5,1},{1,5,6},{1,6,2},{2,6,7},{2,7,3},
                                {3,7,4},{3,4,0},{4,7,6},{4,6,5}};
    std::array<Triangle,10> mesh;
    for (unsigned i=0; i<mesh.size(); ++i)
        mesh[i] = {{vertices[faces[i][0]],vertices[faces[i][1]],vertices[faces[i][2]]},color};
    frame.model(mesh,x,z,scale,0,lift);
}
}

void drawCockpit(Image& dest, const Rect& viewport, const UnitClass& pilot, float heading, bool paused)
{
    if (viewport.w < 1 || viewport.h < 1) return;
    auto& game = *GameMan::Instance();
    auto& map = *game.GetMap();
    const int player = game.LocalPlayer().getPlayerNumber();
    const int width = std::min(320,viewport.w);
    CockpitFrame frame(width,std::max(1,viewport.h*width/viewport.w),pilot,heading,dest.getSurface());
    frame.ground(map,player);
    const auto tile = pilot.getPosition();
    for (int y=std::max(0,tile.y-24); y<std::min(map.h,tile.y+25); ++y)
        for (int x=std::max(0,tile.x-24); x<std::min(map.w,tile.x+25); ++x) {
            auto* cell = map.getCell(SPoint(static_cast<int16_t>(x), static_cast<int16_t>(y)));
            if (cell->isExplored(player) && cell->isMountain())
                marker(frame,x+.5f,y+.5f,{1,.6f,1},{132,97,75});
        }
    for (auto group=game.getObjectsBegin(); group!=game.getObjectsEnd(); ++group)
        for (const auto& [id,obj] : group->second) {
            if (obj.get()==&pilot || obj->getStatus(STATUS_DESTROYED | STATUS_PICKEDUP) ||
                !map.cellExists(obj->getPosition()) || !map.getCell(obj->getPosition())->isExplored(player))
                continue;
            const auto center = obj->hasAttribute(OBJECT_WEAPON) ? obj->getRealPosition() : obj->getCombatPosition();
            const float x=float(center.x)/BLOCKSIZE, z=float(center.y)/BLOCKSIZE;
            const auto& name = obj->getObjectName();
            if (name=="Trike" || name=="Raider" || name=="Raider Trike")
                frame.model(trike,x,z,{1,1,1},-obj->facingOctant()*float(M_PI/4));
            else if (name=="Harvester")
                frame.model(harvester,x,z,{1,1,1},-obj->facingOctant()*float(M_PI/4));
            else if (name=="Windtrap" || name=="Refinery") {
                const auto size = obj->getSize();
                const std::span<const Triangle> mesh = name=="Windtrap" ?
                    std::span<const Triangle>(windtrap) : std::span<const Triangle>(refinery);
                frame.model(mesh,x,z,{float(size.x)/BLOCKSIZE,float(size.x)/BLOCKSIZE,float(size.x)/BLOCKSIZE},0);
            } else {
                const auto& shape = CockpitGeometry::silhouette(*obj);
                const float size = obj->hasAttribute(OBJECT_WEAPON) ? 1.f : float(obj->getSize().x)/BLOCKSIZE;
                frame.model(shape.triangles,x,z,{size*shape.scale.x,size*shape.scale.y,size*shape.scale.z},
                            CockpitGeometry::heading(*obj),CockpitGeometry::lift(*obj),&shape.skin);
            }
        }
    frame.present(dest,viewport);
    const int cx=viewport.x+viewport.w/2, cy=viewport.y+int(viewport.h*.43f);
    if (viewport.w >= 16 && viewport.h >= 20) {
        dest.fillRect(COLOUR_WHITE,Rect(cx-5,cy,3,1));
        dest.fillRect(COLOUR_WHITE,Rect(cx+3,cy,3,1));
    }
    auto* font = FontManager::Instance()->getFont("INTRO:INTRO.FNT");
    std::string controls = "Arrows: drive   P: return";
    if (paused)
        controls = "Paused   F6: resume   P: return";
    else if (const auto* harvester = dynamic_cast<const Harvester*>(&pilot))
        controls = "Cargo " + std::to_string(harvester->cargo()) + "/" + std::to_string(Harvester::cargoCapacity) +
                   "   Arrows: drive   P: return";
    else if (pilot.hasWeapons())
        controls = "Arrows: drive   Space: fire   P: return";
    uint16_t textWidth, textHeight;
    font->extents(controls.c_str(), textWidth, textHeight);
    if (textWidth + 8 <= viewport.w && textHeight + 4 <= viewport.h) {
        const int top = viewport.y + viewport.h - textHeight - 4;
        dest.fillRect(COLOUR_BLACK, Rect(viewport.x, top, viewport.w, textHeight + 4));
        dest.renderText(controls.c_str(), font, viewport.x + 4, top + 2, 105);
    }
}
