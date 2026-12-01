#pragma once

#include <enet/enet.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>

// Dune City uses UDP announcements on port 28746. A distinct signature
// filters out games that do not speak Doon Lunacy's match protocol.
class LanDiscovery {
public:
    using Clock = std::chrono::steady_clock;
    struct Endpoint {
        std::string address;
        uint16_t port;
        bool operator==(const Endpoint&) const = default;
    };

    struct Details {
        int mission;
        bool duel;
        std::string mapName{};
        bool operator==(const Details&) const = default;
    };
    struct Announcement {
        Endpoint endpoint;
        std::optional<Details> details;
        bool withdrawn;
    };

    explicit LanDiscovery(bool listen) {
        initialized = enet_initialize() == 0;
        if (!initialized) return;
        socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
        if (!available()) return;
        ENetAddress local{ENET_HOST_ANY, discoveryPort};
        bool configured = enet_socket_set_option(socket, ENET_SOCKOPT_NONBLOCK, 1) == 0;
        const bool canBroadcast = enet_socket_set_option(socket, ENET_SOCKOPT_BROADCAST, 1) == 0;
        const bool bound = enet_socket_set_option(socket, ENET_SOCKOPT_REUSEADDR, 1) == 0 &&
                           enet_socket_bind(socket, &local) == 0;
        // A host can still advertise periodically if the discovery port is already in use.
        configured = configured && (listen ? bound : canBroadcast);
        if (!configured) {
            enet_socket_destroy(socket);
            socket = ENET_SOCKET_NULL;
        }
    }
    LanDiscovery(const LanDiscovery&) = delete;
    LanDiscovery& operator=(const LanDiscovery&) = delete;
    ~LanDiscovery() {
        withdraw();
        if (available()) enet_socket_destroy(socket);
        if (initialized) enet_deinitialize();
    }
    bool available() const { return socket != ENET_SOCKET_NULL; }
    void requestGames() {
        if (!available()) return;
        auto packet = requestPacket;
        broadcast(packet.data(), packet.size());
    }
    void announce(uint16_t gamePort, std::optional<Details> details = {}) {
        if (!available()) return;
        std::array<unsigned char, 11> bytes{};
        ENetBuffer buffer{};
        buffer.data = bytes.data();
        buffer.dataLength = bytes.size();
        ENetAddress source{};
        const int length = enet_socket_receive(socket, &source, &buffer, 1);
        if (length == static_cast<int>(requestPacket.size()) &&
            std::memcmp(bytes.data(), requestPacket.data(), requestPacket.size()) == 0)
            requested = true;
        const auto now = Clock::now();
        if (now < nextAnnouncement && (!requested || now < nextReply)) return;
        requested = false;
        nextReply = now + std::chrono::milliseconds(100);
        nextAnnouncement = now + std::chrono::seconds(1);
        announcedPort = gamePort;
        send(gamePort, false, details);
    }
    void withdraw() {
        if (!announcedPort) return;
        send(announcedPort, true, {});
        announcedPort = 0;
        nextAnnouncement = Clock::time_point::min();
    }
    std::optional<Announcement> receive() {
        if (!available()) return {};
        std::array<unsigned char, 11 + maxName> bytes{};
        ENetBuffer buffer{};
        buffer.data = bytes.data();
        buffer.dataLength = bytes.size();
        ENetAddress source{};
        const int length = enet_socket_receive(socket, &source, &buffer, 1);
        const bool named = length > 10 && length <= 10 + maxName && bytes[5] == 3;
        if ((!named && length != 8 && length != 10) ||
            std::memcmp(bytes.data(), signature.data(), signature.size()) != 0 ||
            (!named && bytes[5] > 1) || (bytes[5] == 1 && length != 8)) return {};
        const uint16_t port = (bytes[6] << 8) | bytes[7];
        char ip[16];
        if (!port || enet_address_get_host_ip(&source, ip, sizeof(ip)) < 0) return {};
        Announcement announcement{{ip, port}, {}, bytes[5] == 1};
        if (length >= 10) {
            if (bytes[8] < 1 || bytes[8] > 10 || bytes[9] > 1) return {};
            announcement.details = Details{bytes[8], bytes[9] == 1};
            if (named) {
                if (!std::all_of(bytes.begin() + 10, bytes.begin() + length, printable)) return {};
                announcement.details->mapName.assign(bytes.begin() + 10, bytes.begin() + length);
            }
        }
        return announcement;
    }
private:
    static constexpr int maxName = 32;
    static bool printable(unsigned char ch) { return ch >= 32 && ch <= 126; }

    void send(uint16_t gamePort, bool withdrawn, std::optional<Details> details) {
        std::array<unsigned char, 10 + maxName> bytes{};
        std::memcpy(bytes.data(), signature.data(), signature.size());
        bytes[5] = withdrawn ? 1 : 0;
        bytes[6] = static_cast<unsigned char>(gamePort >> 8);
        bytes[7] = static_cast<unsigned char>(gamePort);
        broadcast(bytes.data(), 8); // Keep the original advertisement for older browsers.
        if (details && details->mission >= 1 && details->mission <= 10) {
            bytes[8] = static_cast<unsigned char>(details->mission);
            bytes[9] = static_cast<unsigned char>(details->duel);
            broadcast(bytes.data(), 10);
            const auto name = details->mapName.substr(0, maxName);
            if (!name.empty() && std::all_of(name.begin(), name.end(), printable)) {
                bytes[5] = 3;
                std::copy(name.begin(), name.end(), bytes.begin() + 10);
                broadcast(bytes.data(), 10 + name.size());
            }
        }
    }
    void broadcast(void* data, size_t length) {
        ENetBuffer buffer{};
        buffer.data = data;
        buffer.dataLength = length;
        ENetAddress destination{ENET_HOST_BROADCAST, discoveryPort};
        if (enet_socket_send(socket, &destination, &buffer, 1) < 0) {
            // On a loopback-only system two local game processes can still discover each other.
            destination.host = ENET_HOST_TO_NET_32(0x7fffffff);
            enet_socket_send(socket, &destination, &buffer, 1);
        }
    }
    static constexpr uint16_t discoveryPort = 28746;
    static constexpr std::array<unsigned char, 5> signature{'D','O','O','N',1};
    static constexpr std::array<unsigned char, 6> requestPacket{'D','O','O','N',1,2};
    bool requested = false;
    Clock::time_point nextReply = Clock::time_point::min();
    ENetSocket socket = ENET_SOCKET_NULL;
    uint16_t announcedPort = 0;
    bool initialized = false;
    Clock::time_point nextAnnouncement = Clock::time_point::min();
};
