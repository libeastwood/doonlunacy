#include "SplitMice.h"
#include <array>
#include <chrono>
#include <string_view>
#if defined(__linux__)
#include <cerrno>
#include <filesystem>
#include <fcntl.h>
#include <linux/input.h>
#include <set>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

struct SplitMice::Devices {
#if defined(__linux__)
    struct Mouse {
        int fd = -1;
        std::filesystem::path path;
        float dx = 0, dy = 0;
        bool resync = false;
    };
    std::array<Mouse, 2> mice;
    bool eligible = false, usingDevices = false;
    std::chrono::steady_clock::time_point nextScan{};
    Devices() {
        const char *driver = SDL_GetCurrentVideoDriver();
        int count = 0;
        SDL_free(SDL_GetMice(&count));
        eligible = driver && std::string_view(driver) == "wayland" && count < 2;
    }
    ~Devices() {
        for (auto &m : mice)
            if (m.fd >= 0)
                close(m.fd);
    }

    void scan() {
        namespace fs = std::filesystem;
        std::set<fs::path> paths;
        for (auto dir : {"/dev/input/by-id", "/dev/input/by-path"}) {
            std::error_code ec;
            for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
                if (!it->path().filename().string().ends_with("-event-mouse"))
                    continue;
                auto path = fs::canonical(it->path(), ec);
                if (!ec)
                    paths.insert(path);
                else
                    ec.clear();
            }
        }
        for (const auto &path : paths) {
            if (path == mice[0].path || path == mice[1].path)
                continue;
            Mouse *seat = mice[0].fd < 0 ? &mice[0] : mice[1].fd < 0 ? &mice[1] : nullptr;
            if (!seat)
                break;
            const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
            if (fd < 0)
                continue;
            unsigned long rel = 0;
            if (ioctl(fd, EVIOCGBIT(EV_REL, sizeof(rel)), &rel) < 0 || (rel & 3) != 3) {
                close(fd);
                continue;
            }
            seat->fd = fd;
            seat->path = path;
        }
        if (mice[0].fd >= 0 && mice[1].fd >= 0)
            usingDevices = true;
        if (!usingDevices)
            for (auto &m : mice)
                if (m.fd >= 0) {
                    close(m.fd);
                    m = {};
                }
    }

    void remove(size_t i, const std::function<void(const SDL_Event &)> &deliver) {
        auto &m = mice[i];
        if (m.fd < 0)
            return;
        close(m.fd);
        m = {};
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_REMOVED;
        e.mdevice.which = static_cast<SDL_MouseID>(i + 1);
        deliver(e);
    }
    void pump(bool focused, const std::function<void(const SDL_Event &)> &deliver) {
        if (!eligible)
            return;
        if (!focused) {
            for (size_t i = 0; i < mice.size(); ++i)
                remove(i, deliver);
            usingDevices = false;
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        if ((mice[0].fd < 0 || mice[1].fd < 0) && now >= nextScan) {
            nextScan = now + std::chrono::seconds(1);
            scan();
        }
        if (!usingDevices)
            return;
        for (size_t i = 0; i < mice.size(); ++i) {
            auto &m = mice[i];
            if (m.fd < 0)
                continue;
            input_event reports[64];
            const auto n = read(m.fd, reports, sizeof reports);
            if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
                remove(i, deliver);
                continue;
            }
            const auto device = static_cast<SDL_MouseID>(i + 1);
            for (ssize_t j = 0; j < n / static_cast<ssize_t>(sizeof(input_event)); ++j) {
                const auto &r = reports[j];
                SDL_Event e{};
                if (r.type == EV_SYN && r.code == SYN_DROPPED) {
                    m.resync = true;
                    m.dx = m.dy = 0;
                    e.type = SDL_EVENT_MOUSE_REMOVED;
                    e.mdevice.which = device;
                    deliver(e);
                } else if (m.resync) {
                    if (r.type == EV_SYN && r.code == SYN_REPORT)
                        m.resync = false;
                } else if (r.type == EV_REL) {
                    if (r.code == REL_X)
                        m.dx += r.value;
                    if (r.code == REL_Y)
                        m.dy += r.value;
                } else if ((r.type == EV_SYN && r.code == SYN_REPORT) || r.type == EV_KEY) {
                    if (m.dx || m.dy) {
                        e.type = SDL_EVENT_MOUSE_MOTION;
                        e.motion.which = device;
                        e.motion.xrel = m.dx;
                        e.motion.yrel = m.dy;
                        deliver(e);
                        m.dx = m.dy = 0;
                    }
                    if (r.type == EV_KEY &&
                        (r.code == BTN_LEFT || r.code == BTN_RIGHT || r.code == BTN_MIDDLE) && r.value <= 1) {
                        e = {};
                        e.type = r.value ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                        e.button.which = device;
                        // evdev has no click count. Pass the hardware report time to the seat.
                        e.button.timestamp = SDL_SECONDS_TO_NS(static_cast<Uint64>(r.input_event_sec)) +
                                             SDL_US_TO_NS(static_cast<Uint64>(r.input_event_usec));
                        e.button.button = r.code == BTN_LEFT    ? SDL_BUTTON_LEFT
                                          : r.code == BTN_RIGHT ? SDL_BUTTON_RIGHT
                                                                : SDL_BUTTON_MIDDLE;
                        deliver(e);
                    }
                }
            }
        }
    }
#endif
};

SplitMice::SplitMice() : devices(std::make_unique<Devices>()) {}
SplitMice::~SplitMice() = default;
bool SplitMice::active() const {
#if defined(__linux__)
    return devices->usingDevices;
#else
    return false;
#endif
}
void SplitMice::poll(bool focused, const std::function<void(const SDL_Event &)> &deliver) {
#if defined(__linux__)
    devices->pump(focused, deliver);
#else
    (void)focused;
    (void)deliver;
#endif
}
