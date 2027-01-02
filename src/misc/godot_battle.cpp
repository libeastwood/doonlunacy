#include "BattleObserver.h"
#include "BattleOrderCodec.h"
#include "BattleViewCodec.h"
#include "gui2/MapWidget.h"
#include "ObserverMailbox.h"
#include <chrono>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>

// The same-page transport never uploads the user-provided asset data.
// Native frame boundaries and applyPlayerOrder remain authoritative.
EM_JS(int, webObserverMode, (), {
    const bridge = globalThis.DoonNativeObserver;
    return bridge ? bridge.mode() : 0;
});
EM_JS(int, webObserverPublish, (const char* raw, int length), {
    try {
        const bridge = globalThis.DoonNativeObserver;
        return bridge && bridge.publish(UTF8ToString(raw, length)) ? 1 : 0;
    } catch (_) { return 0; }
});
EM_JS(int, webBeginControlFrame, (int eligible), {
    try { return globalThis.DoonNativeObserver?.nativeBegin(!!eligible) ? 1 : 0; }
    catch (_) { return 0; }
});
EM_JS(void, webControlAvailable, (int eligible), {
    try { globalThis.DoonNativeObserver?.nativeAvailable(!!eligible); } catch (_) {}
});
EM_JS(void, webInvalidateControl, (), {
    try { globalThis.DoonNativeObserver?.nativeInvalidate(); } catch (_) {}
});
EM_JS(int, webTakeView, (char* buffer, int capacity), {
    try {
        const raw = globalThis.DoonNativeObserver?.nativeTakeView();
        if (!raw) return 0;
        stringToUTF8(raw, buffer, capacity);
        return lengthBytesUTF8(raw);
    } catch (_) { return 0; }
});
EM_JS(int, webVerifyGeneration, (), {
    try {
        if (new URLSearchParams(location.search).get("verify") !== "1") return -1;
        return globalThis.DoonNativeObserver?.verificationGeneration() ?? -1;
    } catch (_) { return -1; }
});
EM_JS(int, webReadPilot, (char* buffer, int capacity), {
    try {
        const raw = globalThis.DoonNativeObserver?.nativePilot();
        if (!raw) return 0;
        stringToUTF8(raw, buffer, capacity);
        return lengthBytesUTF8(raw);
    } catch (_) { return 0; }
});
EM_JS(int, webTakeOrder, (char* buffer, int capacity), {
    try {
        const command = globalThis.DoonNativeObserver?.nativeTake();
        if (!command) return 0;
        stringToUTF8(command, buffer, capacity);
        return lengthBytesUTF8(command);
    } catch (_) { return 0; }
});
EM_JS(void, webOrderResult, (int accepted), {
    try { globalThis.DoonNativeObserver?.nativeResult(!!accepted); } catch (_) {}
});
#endif
#include "Application.h"
#include "Campaign.h"
#include "CockpitGeometry.h"
#include "CampaignCheckpoint.h"
#include "CampaignRegions.h"
#include <charconv>
#include "GameMan.h"
#include "GameData.h"
#include "DataCache.h"
#include <set>
#include "Network/MatchOrders.h"
#include "objects/BuilderClass.h"
#include "objects/Harvester.h"
#include "Settings.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>

// Godot is a presentation client. The same game objects and movement, fog,
// projectile and scenario rules as the SDL game run in this process.
namespace {
char terrainCode(TerrainClass& tile)
{
    if (tile.isMountain()) return '2';
    if (tile.isRock()) return '1';
    if (tile.isThickSpice()) return '4';
    if (tile.isSpice()) return '3';
    return '0';
}

void hexByte(std::string& bytes, uint8_t value)
{
    constexpr char digits[] = "0123456789abcdef";
    bytes.push_back(digits[value >> 4]);
    bytes.push_back(digits[value & 15]);
}

void emitTexture(std::ostream& out, const Image& image, int frameWidth, bool transparent)
{
    const auto size = image.getSize();
    auto palette = image.getPalette();
    std::string bytes;
    bytes.reserve(size.x * size.y * 8);
    for (int y=0; y<size.y; ++y) {
        for (int x=0; x<size.x; ++x) {
            const auto index = image.getPixel(UPoint(x, y));
            const auto color = palette[index];
            hexByte(bytes,color.r);
            hexByte(bytes,color.g);
            hexByte(bytes,color.b);
            hexByte(bytes,!index && transparent ? 0 : 255);
        }
    }
    out << '[' << size.x << ',' << size.y << ',' << frameWidth << ',' << std::quoted(bytes) << ']';
}

#ifdef HAVE_EASTWOOD_ART_SCALERS
// Scale individual frames so adjacent atlas entries cannot influence edges.
void emitMmpx(std::ostream& out, const Image& sheet, int width)
{
    const auto size = sheet.getSize();
    const int frames = size.x/width;
    auto palette = sheet.getPalette();
    eastwood::Surface atlas(size.x*2,size.y*2,8,palette);
    for (int frame=0; frame<frames; ++frame) {
        eastwood::Surface tile(width,size.y,8,palette);
        for (int y=0; y<size.y; ++y)
            for (int x=0; x<width; ++x)
                static_cast<uint8_t*>(tile)[y*tile.pitch()+x] = sheet.getPixel(UPoint(frame*width+x, y));
        const auto scaled = tile.getScaled(eastwood::Mmpx2X);
        for (int y=0; y<scaled.height(); ++y)
            std::copy_n(static_cast<const uint8_t*>(scaled)+y*scaled.pitch(),scaled.width(),
                        static_cast<uint8_t*>(atlas)+y*atlas.pitch()+frame*scaled.width());
    }
    emitTexture(out,Image(atlas),width*2,true);
}
#endif

// Coordinates are normalized; three RGB bytes follow each triangle's nine
// vertex bytes. The map atlas and cockpit mesh are each sent once per sheet.
void emitCockpitMesh(std::ostream& out, const CockpitGeometry::Silhouette& mesh)
{
    std::string bytes, uvs;
    bytes.reserve(mesh.triangles.size()*24);
    uvs.reserve(mesh.triangles.size()*24);
    const auto coordinate = [](float v) { return uint8_t(std::lround(v*255.f)); };
    const auto texCoord = [&](float v) {
        const auto fixed = uint16_t(std::lround(v*65535.f));
        hexByte(uvs,uint8_t(fixed));
        hexByte(uvs,uint8_t(fixed >> 8));
    };
    for (const auto& triangle : mesh.triangles) {
        for (const auto& point : triangle.points) {
            hexByte(bytes,coordinate(point.x+.5f));
            hexByte(bytes,coordinate(point.y));
            hexByte(bytes,coordinate(point.z+.5f));
        }
        hexByte(bytes,triangle.color.r);
        hexByte(bytes,triangle.color.g);
        hexByte(bytes,triangle.color.b);
        for (const auto& uv : triangle.uv) {
            texCoord(uv.u);
            texCoord(uv.v);
        }
    }
    out << "{\"scale\":[" << mesh.scale.x << ',' << mesh.scale.y << ',' << mesh.scale.z
        << "],\"triangles\":" << std::quoted(bytes);
    if (!mesh.skin.pixels.empty()) {
        std::string pixels;
        pixels.reserve(mesh.skin.pixels.size()*8);
        for (const auto index : mesh.skin.pixels) {
            const auto color = mesh.skin.palette[index];
            hexByte(pixels,color.r);
            hexByte(pixels,color.g);
            hexByte(pixels,color.b);
            hexByte(pixels,255);
        }
        out << ",\"uvs\":" << std::quoted(uvs) << ",\"skin\":[" << mesh.skin.width << ','
            << mesh.skin.height << ',' << mesh.skin.width << ',' << std::quoted(pixels) << ']';
    }
    out << '}';
}

// Measure the two horizontal world axes independently from east- and
// north-facing SHP silhouettes. The projected image height includes the roof.
void spriteGuides()
{
    struct Guide { const char* name; const char* graphic; int footprint; bool mobile; };
    const Guide guides[] = {{"trike","ObjPic_Trike",16,true},{"harvester","ObjPic_Harvester",16,true},
                            {"windtrap","ObjPic_Windtrap",32,false},{"refinery","ObjPic_Refinery",48,false}};
    std::cout << '{';
    bool comma = false;
    for (const auto& guide : guides) {
        auto sheet = DataCache::Instance()->getGameData(guide.graphic)->getImage();
        const auto size = sheet->getSize();
        const int frameWidth = guide.mobile ? size.x/8 : guide.footprint;
        const auto bounds = [&](int frame) {
            int left=frameWidth,right=-1,top=size.y,bottom=-1;
            for (int y=0; y<size.y; ++y)
                for (int x=0; x<frameWidth; ++x)
                    if (sheet->getPixel(UPoint(frame*frameWidth+x, y))) {
                        left=std::min(left,x); right=std::max(right,x);
                        top=std::min(top,y); bottom=std::max(bottom,y);
                    }
            return std::array<int,2>{right-left+1,bottom-top+1};
        };
        const int intact = std::min(2,int(size.x)/frameWidth-1);
        const auto east = bounds(guide.mobile ? 0 : intact);
        const auto north = bounds(guide.mobile ? 2 : intact);
        if (comma) std::cout << ',';
        comma = true;
        std::cout << std::quoted(guide.name) << ":{\"frame_width\":" << frameWidth
                  << ",\"frame_height\":" << size.y << ",\"length_px\":" << east[0]
                  << ",\"width_px\":" << (guide.mobile ? north[0] : north[1]) << '}';
    }
    std::cout << '}' << std::endl;
}

struct BattleView {
    HOUSETYPE house = HOUSE_ATREIDES;
    int scenario = 1;
    std::vector<std::string> known;
    std::vector<std::vector<int>> tiles;
    std::set<std::string> sheets;
    std::string orderFeedback;
    SkirmishOutcome outcome = SkirmishOutcome::Ongoing;
    bool nativeControl = false, paused = false, checkpoint = false;
    int64_t pilot = -1;
    float heading = 0;
    int verificationGeneration = -1;
};

std::string sheetKey(std::string name, int house)
{
    return name + "#" + std::to_string(house);
}

void writeCheckpoint(std::ostream& out)
{
    out << "\"checkpoint\":[";
    if (auto saved = loadCampaignCheckpoint()) {
        constexpr const char* names[] = {"atreides", "ordos", "harkonnen"};
        out << std::quoted(names[saved->house]) << ',' << saved->scenario << ',' << campaignMission(saved->scenario);
    }
    out << ']';
}

void writeBuildPreview(std::ostream& out, GameMan& game, const PlayerOrder& request)
{
    const auto yard = std::dynamic_pointer_cast<BuilderClass>(game.getObject(request.object));
    const auto& player = game.LocalPlayer();
    auto* map = game.GetMap();
    if (!yard || yard->getOwner() != player || request.argument >= yard->constructionOptions().size() ||
        request.x < 0 || request.y < 0 || request.x >= map->w || request.y >= map->h)
        return;
    const auto size = yard->constructionOptions()[request.argument].footprint;
    if (request.x + size.x <= map->w && request.y + size.y <= map->h) {
        for (int y = request.y; y < request.y + size.y; ++y)
            for (int x = request.x; x < request.x + size.x; ++x)
                if (!map->getCell(SPoint(x, y))->isExplored(player.getPlayerNumber()))
                    return;
    }
    out << "\"build_preview\":[" << request.object << ',' << request.argument << ','
        << request.x << ',' << request.y << ','
        << yard->canPlaceBuilding(SPoint(request.x, request.y), request.argument) << "],";
}

std::string encodeSnapshot(GameMan& game, BattleView& view, const PlayerOrder* preview,
                           const SPoint* center = nullptr, const ObjectMap* selection = nullptr)
{
    auto* map = game.GetMap();
    auto& known = view.known;
    const bool initial = known.empty();
    if (initial) {
        known.assign(map->h, std::string(map->w, '5'));
        view.tiles.assign(map->h,std::vector<int>(map->w));
    }
    const auto& player = game.LocalPlayer();
    std::ostringstream out;
    if (center) {
        out << "{\"center\":[" << center->x << ',' << center->y << "],";
        if (view.nativeControl) {
            if (view.house >= HOUSE_ATREIDES && view.house <= HOUSE_HARKONNEN) {
                out << "\"native_house\":" << static_cast<int>(view.house)
                    << ",\"scenario\":" << view.scenario
                    << ",\"mission\":" << campaignMission(view.scenario) << ',';
            }
            out << "\"native_paused\":" << (view.paused ? "true" : "false")
                << ",\"native_pilot\":" << view.pilot << ",\"native_heading\":" << view.heading
                << ",\"native_checkpoint\":" << (view.checkpoint ? "true" : "false") << ',';
            if (view.checkpoint) { writeCheckpoint(out); out << ','; }
            if (view.verificationGeneration >= 0) {
                out << "\"native_generation\":" << view.verificationGeneration
                    << ",\"native_digest\":\"" << std::hex << matchStateDigest(game) << std::dec << "\",";
            }
        }
    } else {
        const char* result = view.outcome == SkirmishOutcome::Victory ? "Victory" :
                             view.outcome == SkirmishOutcome::Defeat ? "Defeat" : "Ongoing";
        out << "{\"credits\":" << player.getCredits() << ",\"spice\":" << player.getStoredSpice()
            << ",\"quota\":" << game.campaignObjective().quota << ",\"result\":" << std::quoted(result) << ',';
        out << "\"scenario\":" << view.scenario << ",\"mission\":" << campaignMission(view.scenario) << ',';
        if (view.outcome == SkirmishOutcome::Victory) {
            out << "\"regions\":[";
            bool first = true;
            for (const auto &region : nextCampaignRegions(view.house, campaignMission(view.scenario))) {
                if (!first) out << ',';
                out << '[' << region.number << ',' << region.scenario << ']';
                first = false;
            }
            out << "],";
        }
        if (!view.orderFeedback.empty()) {
            out << "\"order_feedback\":" << std::quoted(view.orderFeedback) << ',';
            view.orderFeedback.clear();
        }
        if (preview && view.outcome == SkirmishOutcome::Ongoing) writeBuildPreview(out, game, *preview);
    }
    if (!initial) out << "\"tiles\":[";
    bool comma = false;
    for (int y=0; y<map->h; ++y) {
        for (int x=0; x<map->w; ++x) {
            auto& cell = *map->getCell(SPoint(x, y));
            const char code = cell.isExplored(player.getPlayerNumber()) ? terrainCode(cell) : '5';
            const int tile = code=='5' ? 0 : cell.getTile();
            if (!initial && (known[y][x] != code || view.tiles[y][x] != tile)) {
                if (comma) out << ',';
                out << '[' << x << ',' << y << ',' << (code-'0') << ',' << tile << ']';
                comma = true;
            }
            known[y][x] = code;
            view.tiles[y][x] = tile;
        }
    }
    if (initial) {
        const auto start = game.getTacticalPos();
        out << "\"start\":[" << start.x << ',' << start.y << "],\"map\":[";
        for (int y=0; y<map->h; ++y)
            out << (y ? "," : "") << std::quoted(known[y]);
    }
    out << ']';
    if (initial) {
        if (!center) {
            out << ',';
            writeCheckpoint(out);
        }
        out << ",\"atlas\":";
        emitTexture(out,*DataCache::Instance()->getGameData("ObjPic_AllTerrain")->getImage(),BLOCKSIZE,false);
        out << ",\"texture_map\":[";
        for (int y=0; y<map->h; ++y) {
            if (y) out << ',';
            out << '[';
            for (int x=0; x<map->w; ++x)
                out << (x ? "," : "") << view.tiles[y][x];
            out << ']';
        }
        out << ']';
    }
    std::ostringstream sheets;
    bool sheetComma = false;
    out << ",\"objects\":[";
    comma = false;
    for (auto group=game.getObjectsBegin(); group!=game.getObjectsEnd(); ++group) {
        for (const auto& [id,obj] : group->second) {
            if (obj->getStatus(STATUS_DESTROYED | STATUS_PICKEDUP) || !map->cellExists(obj->getPosition()) ||
                !map->getCell(obj->getPosition())->isExplored(player.getPlayerNumber()))
                continue;
            if (comma) out << ',';
            const bool shot = obj->hasAttribute(OBJECT_WEAPON);
            const auto p = shot ? obj->getRealPosition() : obj->getCombatPosition();
            const int house = obj->getOwner().getHouse();
            const auto key = sheetKey(obj->getObjectName(),house);
            if (view.sheets.insert(key).second) {
                if (sheetComma) sheets << ',';
                sheetComma = true;
                sheets << std::quoted(key) << ':';
                const int frameWidth = CockpitGeometry::spriteFrameWidth(*obj);
                sheets << '[';
                emitTexture(sheets,obj->baseSpriteSheet(),frameWidth,true);
                sheets << ',';
#ifdef HAVE_EASTWOOD_ART_SCALERS
                if (!shot) emitMmpx(sheets,obj->baseSpriteSheet(),frameWidth);
                else sheets << "null";
#else
                sheets << "null";
#endif
                if (!CockpitGeometry::hasAuthoredModel(*obj)) {
                    sheets << ',';
                    emitCockpitMesh(sheets,CockpitGeometry::silhouette(*obj));
                }
                sheets << ']';
            }
            out << '[' << id << ',' << std::quoted(shot ? "Projectile" : obj->getObjectName())
                << ',' << p.x << ',' << p.y << ',' << (obj->hasAttribute(OBJECT_UNIT) ? obj->facingOctant() : 0)
                << ',' << (shot ? 2 : obj->getSize().x) << ',' << (obj->getOwner()==player) << ',' << std::quoted(key) << ',' << obj->getSize().y
                << ',' << obj->baseSpriteFrame() << ",{\"unit\":" << obj->hasAttribute(OBJECT_UNIT)
                << ",\"structure\":" << obj->hasAttribute(OBJECT_STRUCTURE)
                << ",\"flight_height\":" << CockpitGeometry::lift(*obj)
                << ",\"heading\":" << CockpitGeometry::heading(*obj)
                << ",\"hostile\":" << (obj->hasAttribute(OBJECT_UNIT | OBJECT_STRUCTURE) &&
                                       obj->getOwner().getTeam() != player.getTeam());
            if (selection) {
                // Only report the current widget selection on already-visible rows.
                // Compare identity as well as ID (IDs may be recycled).
                const auto it = selection->find(id);
                out << ",\"observer_selected\":" << (it != selection->end() && it->second == obj &&
                    obj->hasAttribute(OBJECT_UNIT | OBJECT_STRUCTURE));
            }
            if (obj->getOwner() == player && obj->hasAttribute(OBJECT_UNIT | OBJECT_STRUCTURE)) {
                out << ",\"health\":" << obj->getHealth() << ",\"max_health\":" << obj->maxHealth();
            }
            if (const auto* unit = dynamic_cast<const UnitClass*>(obj.get());
                unit && obj->getOwner() == player) {
                const bool canPilot = unit->canPilot();
                out << ",\"pilotable\":" << canPilot;
                if (canPilot && unit->hasWeapons())
                    out << ",\"weapon_ready\":" << unit->hasLoadedWeapon();
                if (const auto* harvester = dynamic_cast<const Harvester*>(unit))
                    out << ",\"cargo\":" << harvester->cargo() << ",\"cargo_capacity\":" << Harvester::cargoCapacity;
            }
            const auto* builder = dynamic_cast<const BuilderClass*>(obj.get());
            if (builder && obj->getOwner() == player && !builder->constructionOptions().empty()) {
                out << ",\"plans\":[";
                bool first = true;
                for (const auto& plan : builder->constructionOptions()) {
                    if (!first) out << ',';
                    out << "{\"name\":" << std::quoted(plan.structure) << ",\"cost\":" << plan.cost
                        << ",\"width\":" << plan.footprint.x << ",\"height\":" << plan.footprint.y << '}';
                    first = false;
                }
                out << ']';
            }
            if (builder && obj->getOwner() == player && !builder->unitOptions().empty()) {
                out << ",\"products\":[";
                for (size_t i = 0; i < builder->unitOptions().size(); ++i) {
                    const auto& recipe = builder->unitOptions()[i];
                    if (i) out << ',';
                    out << "{\"name\":" << std::quoted(recipe.unit) << ",\"cost\":" << recipe.cost
                        << ",\"available\":" << (!builder->isProducingUnit() && builder->canProduceUnit(i)) << '}';
                }
                out << ']';
                if (const auto* queued = builder->queuedUnit()) {
                    out << ",\"queued\":" << std::quoted(queued->unit)
                        << ",\"can_cancel_training\":true"
                        << ",\"production_percent\":" << builder->productionPercent()
                        << ",\"exit_blocked\":" << builder->isExitBlocked();
                }
            }
            out << "}]";
            comma = true;
        }
    }
    out << "],\"sheets\":{" << sheets.str() << "}}";
    return out.str();
}

void snapshot(GameMan& game, BattleView& view, const PlayerOrder* preview = nullptr)
{
    std::cout << encodeSnapshot(game, view, preview) << std::endl;
}

bool resetObserver = true;
}

#ifdef __EMSCRIPTEN__
namespace {
bool webEligible = false;
bool webOwns = false;
bool webHandoff = false, webPaused = false, webCheckpoint = false;
HOUSETYPE webHouse = HOUSE_ATREIDES;
int webScenario = 0;
}
#endif

void BattleObserver::reset() noexcept {
    resetObserver = true;
#ifdef __EMSCRIPTEN__
    webEligible = false;
    webOwns = false;
    webHandoff = false;
    webPaused = false;
    webCheckpoint = false;
    webScenario = 0;
    webInvalidateControl();
#endif
}

bool BattleObserver::beginFrame() noexcept
{
#ifdef __EMSCRIPTEN__
    const bool previous = webOwns;
    webOwns = webBeginControlFrame(webEligible) != 0;
    webEligible = false;
    webHandoff = previous != webOwns;
    return webHandoff;
#else
    return false;
#endif
}

bool BattleObserver::ownsInput() noexcept
{
#ifdef __EMSCRIPTEN__
    return webOwns;
#else
    return false;
#endif
}

bool BattleObserver::preserveCockpit() noexcept
{
#ifdef __EMSCRIPTEN__
    return webOwns || webHandoff;
#else
    return false;
#endif
}

void BattleObserver::finishFrame() noexcept
{
#ifdef __EMSCRIPTEN__
    webControlAvailable(webEligible);
    if (!webEligible) webOwns = false;
    webHandoff = false;
#endif
}

void BattleObserver::beforeBattleTick(GameMan& game, MapWidget* widget, bool eligible,
                                      bool& paused, bool campaign, HOUSETYPE house, int scenario) noexcept
{
#ifdef __EMSCRIPTEN__
    webEligible = eligible && game.GetMap() && !game.isCityGame();
    webPaused = paused;
    webCheckpoint = campaign && webEligible;
    webHouse = house;
    webScenario = campaign ? scenario : 0;
    if (!webEligible || !webOwns || !widget) return;
    try {
        char raw[BattleViewCodec::maxBytes + 1]{};
        const int size = webTakeView(raw, sizeof(raw));
        if (size > 0 && size <= int(BattleViewCodec::maxBytes)) {
            const auto view = BattleViewCodec::decode(std::string_view(raw, size));
            if (view) widget->applyExternalView(view->x, view->y, view->selection);
        }
    } catch (...) { /* Keep native input and simulation intact. */ }
    // Limit work per tick. The text grammar checks numeric ranges; the
    // native game checks object ownership, visibility, bounds and validity.
    for (unsigned i = 0; i < 64; ++i) {
        char command[BattleViewCodec::maxBytes + 1]{};
        const int size = webTakeOrder(command, sizeof(command));
        if (!size) break;
        bool accepted = false;
        try {
            if (size > 0 && size <= int(BattleViewCodec::maxBytes)) {
                const std::string_view raw(command, size);
                auto args = raw;
                const auto verb = BattleOrderCodec::token(args);
                if (verb == "pause") {
                    int value = -1;
                    if (BattleOrderCodec::integer(args, value) && (value == 0 || value == 1) &&
                        BattleOrderCodec::token(args).empty()) {
                        paused = value != 0;
                        accepted = true;
                    }
                } else if (verb == "save_checkpoint" && BattleOrderCodec::token(args).empty()) {
                    accepted = campaign && paused && saveCampaignCheckpoint(house, scenario);
                } else if (verb == "leave" && BattleOrderCodec::token(args).empty()) {
                    accepted = widget->leaveExternalCockpit();
                } else if (paused || widget->inCockpit()) {
                    accepted = false;
                } else if (verb == "pilot") {
                    uint32_t id;
                    accepted = BattleOrderCodec::integer(args, id) && BattleOrderCodec::token(args).empty() &&
                               widget->enterExternalCockpit(id);
                } else if (verb == "move_group") {
                    int x = -1, y = -1;
                    auto* map = game.GetMap();
                    if (BattleOrderCodec::integer(args, x) && BattleOrderCodec::integer(args, y) &&
                        x >= 0 && y >= 0 && x < map->w * BLOCKSIZE && y < map->h * BLOCKSIZE) {
                        std::vector<UnitClass*> units;
                        std::set<uint32_t> unique;
                        bool valid = true;
                        while (args.find_first_not_of(" \t\r") != std::string_view::npos) {
                            uint32_t id;
                            if (!BattleOrderCodec::integer(args, id) ||
                                unique.size() >= BattleViewCodec::maxSelection || !unique.insert(id).second) {
                                valid = false;
                                break;
                            }
                            const auto unit = std::dynamic_pointer_cast<UnitClass>(game.getObject(id));
                            if (!unit || unit->getOwner() != game.LocalPlayer() || !unit->canPilot()) {
                                valid = false;
                                break;
                            }
                            units.push_back(unit.get());
                        }
                        accepted = valid && !units.empty() &&
                            moveUnitGroup(*map, SPoint(x / BLOCKSIZE, y / BLOCKSIZE), std::move(units));
                    }
                } else if (verb == "cancel_training") {
                    uint32_t id;
                    if (BattleOrderCodec::integer(args, id) && BattleOrderCodec::token(args).empty()) {
                        const auto builder = std::dynamic_pointer_cast<BuilderClass>(game.getObject(id));
                        accepted = builder && builder->cancelUnitProduction(game.LocalPlayer());
                    }
                } else {
                    const auto order = BattleOrderCodec::decode(raw);
                    accepted = order && applyPlayerOrder(game, *order);
                }
            }
        } catch (...) {
            accepted = false;
        }
        webOrderResult(accepted);
    }
    webPaused = paused;
    if (widget->inCockpit()) {
        if (paused) widget->neutralExternalPilot();
        else {
            char raw[65]{};
            const int size = webReadPilot(raw, sizeof(raw));
            std::string_view args(raw, size > 0 && size < int(sizeof(raw)) ? size : 0);
            int heading, throttle, trigger;
            if (BattleOrderCodec::integer(args, heading) && heading >= -3142 && heading <= 3142 &&
                BattleOrderCodec::integer(args, throttle) && throttle >= -1 && throttle <= 1 &&
                BattleOrderCodec::integer(args, trigger) && (trigger == 0 || trigger == 1) &&
                BattleOrderCodec::token(args).empty())
                widget->applyExternalPilot(heading / 1000.f, throttle, trigger != 0);
            else widget->neutralExternalPilot();
        }
    }
#else
    (void)game;
    (void)widget;
    (void)eligible;
    (void)paused;
    (void)campaign;
    (void)house;
    (void)scenario;
#endif
}

void BattleObserver::present(GameMan& game, int centerX, int centerY, const ObjectMap& selection,
                             int64_t pilot, float heading) noexcept
{
#if !defined(__EMSCRIPTEN__)
    (void)pilot;
    (void)heading;
#endif
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    static const bool enabled = std::getenv("DOON_OBSERVER_DIR") != nullptr;
    if (!enabled || game.isCityGame()) return;
    using Clock = std::chrono::steady_clock;
    static Clock::time_point next;
    const auto now = Clock::now();
    if (now < next) return;
    next = now + std::chrono::milliseconds(50);
    try {
        static Mailbox mailbox(std::getenv("DOON_OBSERVER_DIR"));
        static BattleView view;
        static const MapClass* previous = nullptr;
        const auto* map = game.GetMap();
        if (!map) return;
        if (!mailbox.pump([&](bool fresh) {
            if (fresh || resetObserver || previous != map || int(view.known.size()) != map->h ||
                view.known.empty() || int(view.known.front().size()) != map->w)
                view = BattleView{};
            previous = map;
            resetObserver = false;
            const SPoint center(centerX, centerY);
            return encodeSnapshot(game, view, nullptr, &center, &selection);
        })) resetObserver = true;
    } catch (...) {
        // Never resume a delta chain after an incomplete serialization.
        resetObserver = true;
    }
#elif defined(__EMSCRIPTEN__)
    if (game.isCityGame()) { resetObserver = true; return; }
    try {
        const int mode = webObserverMode();
        if (!mode) return;
        static BattleView view;
        static const MapClass* previous = nullptr;
        const auto* map = game.GetMap();
        if (!map) { resetObserver = true; return; }
        if (mode == 1 || resetObserver || previous != map ||
            int(view.known.size()) != map->h || view.known.empty() ||
            int(view.known.front().size()) != map->w)
            view = BattleView{};
        previous = map;
        view.nativeControl = true;
        view.house = webHouse;
        view.scenario = webScenario;
        view.paused = webPaused;
        view.checkpoint = webCheckpoint;
        view.pilot = pilot;
        view.heading = heading;
        view.verificationGeneration = webVerifyGeneration();
        const SPoint center(centerX, centerY);
        const auto data = encodeSnapshot(game, view, nullptr, &center, &selection);
        resetObserver = !webObserverPublish(data.c_str(), static_cast<int>(data.size()));
    } catch (...) {
        resetObserver = true;
    }
#endif
}

int runBattleEngine(int argc,char** argv) try
{
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    Application::Instance()->Init();
    if (argc==2 && std::string_view(argv[1])=="--sprite-guides") {
        spriteGuides();
        Application::Destroy();
        Settings::Destroy();
        return 0;
    }
    auto& game = *GameMan::Instance();
    BattleView view;
    for (int i = 1; i < argc; i += 2) {
        if (i + 1 >= argc) return 1;
        const std::string_view option(argv[i]), value(argv[i + 1]);
        if (option == "--house") {
            if (value == "atreides") view.house = HOUSE_ATREIDES;
            else if (value == "ordos") view.house = HOUSE_ORDOS;
            else if (value == "harkonnen") view.house = HOUSE_HARKONNEN;
            else return 1;
        } else if (option == "--scenario") {
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, view.scenario);
            if (parsed.ec != std::errc{} || parsed.ptr != end || !campaignMission(view.scenario)) return 1;
        } else return 1;
    }
    if (!game.LoadScenario(campaignScenarioPath(view.house, view.scenario), view.house,
                           true, campaignMission(view.scenario)))
        return 1;
    std::shared_ptr<UnitClass> pilot;
    snapshot(game,view);
    for (std::string line; std::getline(std::cin,line);) {
        std::istringstream in(line);
        std::string op;
        in >> op;
        uint32_t id;
        if (op=="quit") break;
        if (op=="save_checkpoint") {
            const bool saved = saveCampaignCheckpoint(view.house, view.scenario);
            std::cout << "{\"checkpoint_saved\":" << (saved ? "true" : "false") << ',';
            writeCheckpoint(std::cout);
            std::cout << "}\n" << std::flush;
            continue;
        }
        if (view.outcome != SkirmishOutcome::Ongoing) {
            if (op=="tick") snapshot(game,view);
            continue;
        }
        if (op=="pilot" && in >> id) {
            auto next = std::dynamic_pointer_cast<UnitClass>(game.getObject(id));
            if (next && next->canPilot()) {
                if (pilot) pilot->endPilot();
                pilot=next;
                pilot->beginPilot();
            }
        } else if (op=="leave" && pilot) {
            pilot->endPilot();
            pilot.reset();
        } else if (!pilot && op == "cancel_training" && in >> id) {
            const auto builder = std::dynamic_pointer_cast<BuilderClass>(game.getObject(id));
            view.orderFeedback = builder && builder->cancelUnitProduction(game.LocalPlayer()) ?
                                 "training cancelled" : "training already ended";
        } else if (!pilot && op == "move_group") {
            int x, y;
            if (!(in >> x >> y)) continue;
            auto* map = game.GetMap();
            if (x < 0 || y < 0 || x >= map->w * BLOCKSIZE || y >= map->h * BLOCKSIZE) continue;
            std::vector<UnitClass*> units;
            std::set<uint32_t> requested;
            while (in >> id) {
                if (!requested.insert(id).second) continue;
                const auto unit = std::dynamic_pointer_cast<UnitClass>(game.getObject(id));
                if (unit && unit->canPilot())
                    units.push_back(unit.get());
            }
            view.orderFeedback = moveUnitGroup(*map, SPoint(x / BLOCKSIZE, y / BLOCKSIZE), std::move(units))
                ? "group move accepted" : "group move declined";
        } else if (!pilot && BattleOrderCodec::kind(op)) {
            const auto order = BattleOrderCodec::decode(line);
            view.orderFeedback = op + (order && applyPlayerOrder(game, *order) ? " accepted" : " declined");
        } else if (op=="tick") {
            float dt=0,heading=0;
            int throttle=0,trigger=0;
            if (in >> dt >> heading >> throttle >> trigger && std::isfinite(dt) && std::isfinite(heading)) {
                if (pilot && !pilot->canPilot()) {
                    pilot->endPilot();
                    pilot.reset();
                }
                if (pilot) pilot->pilotInput(std::remainder(heading,2.f*float(M_PI)),
                                             std::clamp(throttle,-1,1),trigger!=0);
                game.Update(std::clamp(dt,0.f,.1f));
                view.outcome = game.getCampaignOutcome();
                if (pilot && view.outcome != SkirmishOutcome::Ongoing) {
                    pilot->endPilot();
                    pilot.reset();
                }
            }
            PlayerOrder preview{OrderKind::Build, 0};
            const bool requested = !pilot && bool(in >> preview.object >> preview.argument >> preview.x >> preview.y);
            snapshot(game, view, requested ? &preview : nullptr);
        }
    }
    pilot.reset();
    Application::Destroy();
    Settings::Destroy();
    return 0;
} catch (const python::error_already_set&) {
    PyErr_Print();
    return 1;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
