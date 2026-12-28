#include "LiveGraphics.h"
#include "LiveModel.h"
#include <filesystem>
#include <fstream>
#include <memory>
#include <unordered_map>
#include <cstdlib>

namespace LiveGraphics {
namespace fs = std::filesystem;
namespace {
bool enabled = false;
SDL_Process* process = nullptr;
fs::path dir;
Uint64 deadline = 0;
Snapshot pending;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
std::unordered_map<int, Surface> tiles;
Snapshot needed;
bool inView = false;
bool rendered = false;
int pose(const Actor& a) { return 8*a.model + (a.facing & 7); }

bool launch()
{
#ifdef __linux__
    const char* program = SDL_getenv("DOON_GODOT");
    const bool automatic = !program || !*program;
    if (automatic) program = "godot4";
    const char* project = SDL_getenv("DOON_GODOT_PROJECT");
    if (!project || !*project) {
        project = fs::exists(GAME_DIR "/godot/live_view.gd") ? GAME_DIR "/godot" : BUILD_GAME_DIR "/godot";
    }
    char path[] = "/tmp/doon-view-XXXXXX";
    if (!mkdtemp(path)) return false;
    dir = path;
    const char* args[] = {program, "--path", project, "--audio-driver", "Dummy",
        "--headless", "--script",
        "res://live_view.gd", "--", path, nullptr};
    process = SDL_CreateProcess(args, false);
    if (!process && automatic) {
        args[0] = "godot";
        process = SDL_CreateProcess(args, false);
    }
#endif
    return process != nullptr;
}

bool update()
{
    if (!process) return true;
    int status;
    if (SDL_WaitProcess(process, false, &status)) {
        SDL_DestroyProcess(process);
        process = nullptr;
        return false;
    }
    const auto output = dir / "ready.png";
    if (!pending.empty()) {
        if (!fs::exists(output)) return SDL_GetTicks() < deadline;
        Surface atlas(SDL_LoadPNG(output.string().c_str()), SDL_DestroySurface);
        fs::remove(output);
        if (!atlas || atlas->w != 1024 || atlas->h != 64 * int((pending.size()+15)/16))
            return false;
        for (size_t i = 0; i < pending.size(); ++i) {
            SDL_Rect r{64*int(i%16),64*int(i/16),64,64};
            Surface tile(SDL_CreateSurface(64,64,SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
            if (!tile || !SDL_SetSurfaceBlendMode(atlas.get(), SDL_BLENDMODE_NONE) ||
                !SDL_BlitSurface(atlas.get(), &r, tile.get(), nullptr)) return false;
            // An empty but valid PNG must not make a visible actor disappear.
            bool opaque = false;
            for (int y = 0; y < tile->h && !opaque; ++y) {
                const auto* row = static_cast<const Uint8*>(tile->pixels) + y*tile->pitch;
                for (int x = 0; x < tile->w; ++x)
                    if (row[4*x+3] >= 128) { opaque = true; break; }
            }
            if (!opaque) return false;
            tiles.insert_or_assign(pose(pending[i]), std::move(tile));
        }
        pending.clear();
    }
    return true;
}
}

bool requested() { return enabled; }
bool renderedInView() { return rendered; }
void shutdown()
{
    enabled = false;
    if (process) {
        SDL_KillProcess(process, true);
        SDL_DestroyProcess(process);
        process = nullptr;
    }
    std::error_code ec;
    if (!dir.empty()) fs::remove_all(dir, ec);
    dir.clear();
    pending.clear();
    tiles.clear();
    needed.clear();
    inView = false;
}
void toggle()
{
    if (enabled) shutdown();
    else enabled = true;
}

SDL_Keycode shortcut()
{
    const char* name = SDL_getenv("DOON_GRAPHICS_KEY");
    const auto key = name && *name ? SDL_GetKeyFromName(name) : SDLK_F10;
    // Preserve map groups, navigation, campaign controls and multiplayer keys.
    // The multiplayer address editor reads printable ASCII from keydown.
    if (key >= 32 && key <= 126) return SDLK_F10;
    switch (key) {
    case SDLK_UNKNOWN: case SDLK_F5: case SDLK_F6: case SDLK_F11:
    case SDLK_PAUSE: case SDLK_PRINTSCREEN: case SDLK_ESCAPE: case SDLK_RETURN:
    case SDLK_LEFT: case SDLK_RIGHT: case SDLK_UP: case SDLK_DOWN:
    case SDLK_BACKSPACE: case SDLK_KP_PLUS: case SDLK_KP_MINUS:
        return SDLK_F10;
    default:
        return key;
    }
}

void beginView() try
{
    rendered = false;
    if (!enabled) return;
    inView = true;
    if (!update()) shutdown();
} catch (const fs::filesystem_error&) {
    shutdown();
}

bool draw(SDL_Surface* target, const Actor& a)
{
    if (!inView || !target || a.bounds.w <= 0 || a.bounds.h <= 0) return false;
    SDL_Rect clip, visible;
    if (!SDL_GetSurfaceClipRect(target, &clip) || !SDL_GetRectIntersection(&clip, &a.bounds, &visible))
        return false;
    auto it = tiles.find(pose(a));
    if (it == tiles.end()) {
        for (const auto& other : needed)
            if (pose(a) == pose(other)) return false;
        needed.push_back(a);
        return false;
    }
    // SDL's scaled alpha blitter does not support all indexed destinations.
    // Keep the original palette, clipping and per-sprite draw order.
    if (target->format != SDL_PIXELFORMAT_INDEX8 || !SDL_LockSurface(target)) return false;
    const auto* tile = it->second.get();
    bool painted = false;
    for (int y = visible.y; y < visible.y + visible.h; ++y) {
        auto* row = static_cast<Uint8*>(target->pixels) + y * target->pitch;
        auto* src = static_cast<const Uint8*>(tile->pixels) +
                    ((y-a.bounds.y)*64/a.bounds.h)*tile->pitch;
        for (int x = visible.x; x < visible.x + visible.w; ++x) {
            const auto* rgba = src + 4*((x-a.bounds.x)*64/a.bounds.w);
            if (rgba[3] < 128) continue;
            painted = true;
            const bool stripe = a.houseColor >= 0 && (y-a.bounds.y) == a.bounds.h/2;
            row[x] = stripe ? a.houseColor : SDL_MapSurfaceRGB(target, rgba[0], rgba[1], rgba[2]);
        }
    }
    SDL_UnlockSurface(target);
    if (a.model < modelCount) rendered |= painted;
    return painted;
}

void endView() try
{
    inView = false;
    if (!enabled || needed.empty() || !pending.empty()) {
        needed.clear();
        return;
    }
    if (!process && !launch()) return shutdown();
    pending.swap(needed);
    std::ofstream file(dir / "writing");
    for (const auto& a : pending)
        file << a.id << ' ' << a.model << ' ' << a.facing << '\n';
    file.close();
    if (!file) return shutdown();
    fs::rename(dir / "writing", dir / "request");
    deadline = SDL_GetTicks() + 10000;
} catch (const fs::filesystem_error&) {
    shutdown();
}
}
