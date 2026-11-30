#pragma once

#include <enet/enet.h>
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

    explicit LanDiscovery(bool listen) {
        initialized = enet_initialize() == 0;
        if (!initialized) return;
        socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
        if (!available()) return;
        ENetAddress local{ENET_HOST_ANY, discoveryPort};
        bool configured = enet_socket_set_option(socket, ENET_SOCKOPT_NONBLOCK, 1) == 0;
        if (listen) {
            configured = configured && enet_socket_set_option(socket, ENET_SOCKOPT_REUSEADDR, 1) == 0 &&
                         enet_socket_bind(socket, &local) == 0;
        } else {
            configured = configured && enet_socket_set_option(socket, ENET_SOCKOPT_BROADCAST, 1) == 0;
        }
        if (!configured) {
            enet_socket_destroy(socket);
            socket = ENET_SOCKET_NULL;
        }
    }
    LanDiscovery(const LanDiscovery&) = delete;
    LanDiscovery& operator=(const LanDiscovery&) = delete;
    ~LanDiscovery() {
        if (available()) enet_socket_destroy(socket);
        if (initialized) enet_deinitialize();
    }
    bool available() const { return socket != ENET_SOCKET_NULL; }
    void announce(uint16_t gamePort) {
        if (!available() || Clock::now() < nextAnnouncement) return;
        nextAnnouncement = Clock::now() + std::chrono::seconds(1);
        auto bytes = signature;
        bytes[6] = static_cast<unsigned char>(gamePort >> 8);
        bytes[7] = static_cast<unsigned char>(gamePort);
        ENetBuffer buffer{};
        buffer.data = bytes.data();
        buffer.dataLength = bytes.size();
        ENetAddress broadcast{ENET_HOST_BROADCAST, discoveryPort};
        if (enet_socket_send(socket, &broadcast, &buffer, 1) < 0) {
            // On a loopback-only system two local game processes can still discover each other.
            broadcast.host = ENET_HOST_TO_NET_32(0x7fffffff);
            enet_socket_send(socket, &broadcast, &buffer, 1);
        }
    }
    std::optional<Endpoint> receive() {
        if (!available()) return {};
        std::array<unsigned char, 9> bytes{};
        ENetBuffer buffer{};
        buffer.data = bytes.data();
        buffer.dataLength = bytes.size();
        ENetAddress source{};
        if (enet_socket_receive(socket, &source, &buffer, 1) != 8 ||
            std::memcmp(bytes.data(), signature.data(), 6) != 0) return {};
        const uint16_t port = (bytes[6] << 8) | bytes[7];
        char ip[16];
        if (!port || enet_address_get_host_ip(&source, ip, sizeof(ip)) < 0) return {};
        return Endpoint{ip, port};
    }
private:
    static constexpr uint16_t discoveryPort = 28746;
    static constexpr std::array<unsigned char, 8> signature{'D','O','O','N',1,0,0,0};
    ENetSocket socket = ENET_SOCKET_NULL;
    bool initialized = false;
    Clock::time_point nextAnnouncement = Clock::time_point::min();
};
