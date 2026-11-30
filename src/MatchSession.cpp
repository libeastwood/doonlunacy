#include "Network/MatchSession.h"
#include "Network/NetworkPacketTypes.h"
#include <enet/enet.h>
#include <algorithm>
#include <bit>
#include <chrono>
#include <random>
#include <stdexcept>
#include <span>
#include <utility>

namespace {
constexpr uint32_t protocol = 0x444c0007; // Ready confirmations carry the selected mission and rules digest.
constexpr uint32_t contentMismatch = 6; // Doon Lunacy disconnect reason.
constexpr size_t frameHeader = 5, orderWords = 5;
using Clock = std::chrono::steady_clock;

struct ENetRuntime {
    ENetRuntime() {
        if (enet_initialize() != 0)
            throw std::runtime_error("ENet initialization failed");
    }
    ~ENetRuntime() { enet_deinitialize(); }
};

void append(std::vector<uint8_t> &bytes, uint32_t word) {
    for (unsigned i = 0; i < 32; i += 8)
        bytes.push_back(static_cast<uint8_t>(word >> i));
}
uint32_t word(std::span<const uint8_t> bytes, size_t index) {
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i)
        value |= uint32_t(bytes[index * 4 + i]) << (i * 8);
    return value;
}
} // namespace

struct MatchSession::Impl {
    bool duel = false;
    bool inLobby = false, ready = false, peerReady = false;
    bool hosting, running = false, sent = false;
    ENetHost *socket = nullptr;
    ENetPeer *peer = nullptr;
    int map = 1, gameSpeed = 4;
    CityDifficulty difficulty = CityDifficulty::Easiest;
    uint32_t seed = 0, cycle = 0;
    bool rejectedContent = false;
    uint64_t localContent = 0, peerContent = 0;
    uint64_t peerDigest = 0, sentDigest = 0;
    std::string failure;
    PlayerOrders local;
    std::optional<PlayerOrders> remote;
    Clock::time_point turnSentAt;
    Clock::time_point lastProgress = Clock::now();

    explicit Impl(bool host) : hosting(host) {}
    ~Impl() {
        if (peer)
            enet_peer_disconnect_now(peer, NETWORKDISCONNECT_QUIT);
        if (socket)
            enet_host_destroy(socket);
    }
    void send(const std::vector<uint8_t> &data) {
        ENetPacket *packet = enet_packet_create(data.data(), data.size(), ENET_PACKET_FLAG_RELIABLE);
        if (!packet || enet_peer_send(peer, 0, packet) != 0) {
            if (packet)
                enet_packet_destroy(packet);
            failure = "Could not send a multiplayer packet";
            return;
        }
        enet_host_flush(socket);
    }
    void signal(uint32_t type) {
        std::vector<uint8_t> data;
        append(data, type);
        send(data);
    }
    void startIfReady() {
        if (hosting && ready && peerReady && !running) {
            if (localContent != peerContent) {
                enet_peer_disconnect(peer, contentMismatch);
                peer = nullptr;
                inLobby = ready = peerReady = false;
                rejectedContent = true;
                return;
            }
            signal(NETWORKPACKET_STARTGAME);
            running = failure.empty();
            lastProgress = Clock::now();
        }
    }
    void receive(std::span<const uint8_t> data) {
        if (data.size() < 4 || data.size() % 4) {
            failure = "Invalid match packet";
            return;
        }
        const auto type = word(data, 0);
        if (!inLobby && !hosting && type == NETWORKPACKET_SENDGAMEINFO && data.size() == 28 &&
            word(data, 6) >= 1 && word(data, 6) <= 10 &&
            word(data, 5) < cityDifficultyNames.size() &&
            word(data, 4) <= 1 && word(data, 1) == protocol && word(data, 2) >= 1 && word(data, 2) <= 10) {
            map = static_cast<int>(word(data, 2));
            seed = word(data, 3);
            duel = word(data, 4) != 0;
            difficulty = static_cast<CityDifficulty>(word(data, 5));
            gameSpeed = static_cast<int>(word(data, 6));
            inLobby = true;
            return;
        }
        if (inLobby && !running && !peerReady && type == NETWORKPACKET_JOIN_ACK && data.size() == 12) {
            peerContent = word(data, 1) | (uint64_t(word(data, 2)) << 32);
            peerReady = true;
            startIfReady();
            return;
        }
        if (!hosting && ready && peerReady && localContent == peerContent && !running && type == NETWORKPACKET_STARTGAME && data.size() == 4) {
            running = true;
            return;
        }
        if (!running || type != NETWORKPACKET_COMMANDLIST || data.size() < frameHeader * 4 || remote ||
            word(data, 1) != cycle) {
            failure = "Unexpected multiplayer turn";
            return;
        }
        const auto count = word(data, 4);
        if (count > MatchSession::maxOrders || data.size() != (frameHeader + count * orderWords) * 4) {
            failure = "Invalid order count";
            return;
        }
        remote.emplace();
        peerDigest = word(data, 2) | (uint64_t(word(data, 3)) << 32);
        for (size_t i = frameHeader; i < data.size() / 4; i += orderWords) {
            if (word(data, i) > static_cast<uint32_t>(OrderKind::MatchSpeed)) {
                failure = "Unknown order";
                return;
            }
            remote->push_back({static_cast<OrderKind>(word(data, i)), word(data, i + 1),
                               std::bit_cast<int32_t>(word(data, i + 2)),
                               std::bit_cast<int32_t>(word(data, i + 3)), word(data, i + 4)});
        }
    }
};

MatchSession::MatchSession(bool host) : impl(std::make_unique<Impl>(host)) {
    static const ENetRuntime network;
}
MatchSession::~MatchSession() = default;

std::unique_ptr<MatchSession> MatchSession::host(int mission, uint16_t port, bool duel, CityDifficulty difficulty, int gameSpeed) {
    if (gameSpeed < 1 || gameSpeed > 10)
        throw std::invalid_argument("Network game speed must be between 1 and 10");
    if (static_cast<size_t>(difficulty) >= cityDifficultyNames.size())
        throw std::invalid_argument("Unknown city difficulty");
    if (mission < 1 || mission > 10)
        throw std::invalid_argument("Unknown city mission");
    auto session = std::unique_ptr<MatchSession>(new MatchSession(true));
    auto &net = *session->impl;
    ENetAddress address{ENET_HOST_ANY, port};
    // One playing peer and one connection slot for delivering a refusal.
    net.socket = enet_host_create(&address, 2, 1, 0, 0);
    if (!net.socket)
        throw std::runtime_error("Could not open the host port");
    net.socket->maximumPacketSize = (frameHeader + maxOrders * orderWords) * 4;
    net.socket->maximumWaitingData = 128 * 1024;
    net.gameSpeed = gameSpeed;
    net.map = mission;
    net.duel = duel;
    net.difficulty = difficulty;
    net.seed = std::random_device{}();
    return session;
}
std::unique_ptr<MatchSession> MatchSession::join(const std::string &name, uint16_t port) {
    auto session = std::unique_ptr<MatchSession>(new MatchSession(false));
    auto &net = *session->impl;
    ENetAddress address{};
    address.port = port;
    if (name.empty() || enet_address_set_host(&address, name.c_str()) != 0)
        throw std::runtime_error("Unknown host address");
    net.socket = enet_host_create(nullptr, 1, 1, 0, 0);
    if (!net.socket)
        throw std::runtime_error("Could not open the client socket");
    net.socket->maximumPacketSize = (frameHeader + maxOrders * orderWords) * 4;
    net.socket->maximumWaitingData = 128 * 1024;
    net.peer = enet_host_connect(net.socket, &address, 1, protocol);
    if (!net.peer)
        throw std::runtime_error("Could not connect to the host");
    return session;
}

void MatchSession::poll() {
    auto &n = *impl;
    ENetEvent event{};
    // Leave the next reliable packet in ENet until the current turn is consumed.
    while (n.failure.empty() && !n.remote) {
        const int result = enet_host_service(n.socket, &event, 0);
        if (result < 0) {
            n.failure = "Network service failed";
            break;
        }
        if (!result)
            break;
        if (event.peer == n.peer)
            n.lastProgress = Clock::now();
        switch (event.type) {
        case ENET_EVENT_TYPE_CONNECT:
            if (n.hosting) {
                if (event.data != protocol) {
                    enet_peer_disconnect_now(event.peer, NETWORKDISCONNECT_PROTOCOL_MISMATCH);
                    break;
                }
                if (n.peer || n.running) {
                    enet_peer_disconnect(event.peer, NETWORKDISCONNECT_GAME_FULL);
                    break;
                }
                n.rejectedContent = false;
                n.peer = event.peer;
                n.lastProgress = Clock::now();
                std::vector<uint8_t> start;
                for (uint32_t v :
                     {uint32_t(NETWORKPACKET_SENDGAMEINFO), protocol, uint32_t(n.map), n.seed, uint32_t(n.duel),
                      uint32_t(n.difficulty), uint32_t(n.gameSpeed)})
                    append(start, v);
                n.send(start);
                n.inLobby = true;
            }
            break;
        case ENET_EVENT_TYPE_RECEIVE:
            if (event.peer == n.peer)
                n.receive({event.packet->data, event.packet->dataLength});
            enet_packet_destroy(event.packet);
            break;
        case ENET_EVENT_TYPE_DISCONNECT:
            if (event.peer == n.peer) {
                n.peer = nullptr;
                if (n.hosting && !n.running) {
                    n.inLobby = n.ready = n.peerReady = false;
                    break;
                }
                if (n.hosting && !n.duel && event.data == NETWORKDISCONNECT_QUIT)
                    break; // The shared house remains under host control.
                switch (event.data) {
                case contentMismatch: n.failure = "Map or Python rules differ"; break;
                case NETWORKDISCONNECT_GAME_FULL: n.failure = "Game is full"; break;
                case NETWORKDISCONNECT_PROTOCOL_MISMATCH: n.failure = "Incompatible game version"; break;
                case NETWORKDISCONNECT_QUIT: n.failure = n.hosting ? "Peer left the game" : "Host left - rejoin"; break;
                default: n.failure = "Peer disconnected"; break;
                }
            }
            break;
        default:
            break;
        }
    }
    if (n.peer && (!n.inLobby || n.running) && Clock::now() - n.lastProgress > std::chrono::seconds(30))
        n.failure = "Peer timed out";
}

bool MatchSession::inLobby() const { return impl->inLobby && !impl->running && impl->failure.empty(); }
bool MatchSession::localReady() const { return impl->ready; }
bool MatchSession::peerReady() const { return impl->peerReady; }
bool MatchSession::rejectedContent() const { return impl->rejectedContent; }
void MatchSession::confirmReady(uint64_t contentDigest) {
    if (inLobby() && !impl->ready) {
        std::vector<uint8_t> data;
        append(data, NETWORKPACKET_JOIN_ACK);
        append(data, uint32_t(contentDigest));
        append(data, uint32_t(contentDigest >> 32));
        impl->localContent = contentDigest;
        impl->send(data);
        impl->ready = true;
        impl->startIfReady();
    }
}

bool MatchSession::started() const { return impl->running && impl->failure.empty(); }
bool MatchSession::continuingAlone() const {
    return started() && impl->hosting && !impl->duel && !impl->peer;
}
bool MatchSession::waitingForPeer() const {
    return started() && impl->peer && impl->sent && !impl->remote &&
           Clock::now() - impl->turnSentAt >= std::chrono::seconds(1);
}
const std::string &MatchSession::error() const { return impl->failure; }
bool MatchSession::isHost() const { return impl->hosting; }
bool MatchSession::duel() const { return impl->duel; }
CityDifficulty MatchSession::difficulty() const { return impl->difficulty; }
int MatchSession::gameSpeed() const { return impl->gameSpeed; }
int MatchSession::mission() const { return impl->map; }
uint32_t MatchSession::seed() const { return impl->seed; }
uint32_t MatchSession::cycle() const { return impl->cycle; }
uint16_t MatchSession::port() const { return impl->socket->address.port; }

std::optional<std::array<PlayerOrders, 2>> MatchSession::exchange(PlayerOrders &pending, uint64_t digest) {
    auto &n = *impl;
    poll();
    if (!started())
        return {};
    if (continuingAlone()) {
        std::array<PlayerOrders, 2> orders;
        if (n.sent) {
            // The peer quit after this turn was sent. Apply it before any newer input.
            orders[0].swap(n.local);
            n.sent = false;
        } else {
            const auto end = pending.begin() + std::min(pending.size(), maxOrders);
            orders[0].assign(pending.begin(), end);
            pending.erase(pending.begin(), end);
        }
        ++n.cycle;
        return orders;
    }
    if (!n.sent) {
        const auto count = std::min(pending.size(), maxOrders);
        std::vector<uint8_t> data;
        for (uint32_t v : {uint32_t(NETWORKPACKET_COMMANDLIST), n.cycle, uint32_t(digest),
                           uint32_t(digest >> 32), uint32_t(count)})
            append(data, v);
        for (const auto &order : std::span(pending).first(count)) {
            for (uint32_t v : {static_cast<uint32_t>(order.kind), order.object, uint32_t(order.x),
                               uint32_t(order.y), order.argument})
                append(data, v);
        }
        n.send(data);
        if (!n.failure.empty())
            return {};
        n.local.assign(pending.begin(), pending.begin() + count);
        pending.erase(pending.begin(), pending.begin() + count);
        n.sentDigest = digest;
        n.turnSentAt = Clock::now();
        n.sent = true;
    }
    if (!n.remote || !n.failure.empty())
        return {};
    if (n.sentDigest != n.peerDigest) {
        n.failure = n.cycle ? "Simulation mismatch on turn " + std::to_string(n.cycle)
                            : "Game content or initial state differs";
        return {};
    }
    std::array<PlayerOrders, 2> orders;
    orders[n.hosting ? 0 : 1].swap(n.local);
    orders[n.hosting ? 1 : 0].swap(*n.remote);
    n.remote.reset();
    n.sent = false;
    ++n.cycle;
    return orders;
}
