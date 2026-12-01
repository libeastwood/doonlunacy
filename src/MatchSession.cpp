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
constexpr uint32_t protocol = 0x444c0008;
constexpr uint32_t resumeConnection = 0x444c8008;
constexpr uint32_t resumePacket = 0x52534d45;
constexpr uint32_t sessionExpired = 7;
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
ENetHost *openGuestSocket() {
    auto *socket = enet_host_create(nullptr, 1, 1, 0, 0);
    if (socket) {
        socket->maximumPacketSize = (frameHeader + MatchSession::maxOrders * orderWords) * 4;
        socket->maximumWaitingData = 128 * 1024;
    }
    return socket;
}
} // namespace

struct MatchSession::Impl {
    MatchHouses houses = MatchHouses::Shared;
    bool inLobby = false, ready = false, peerReady = false;
    bool hosting, running = false, sent = false;
    ENetHost *socket = nullptr;
    ENetPeer *peer = nullptr;
    ENetPeer *candidate = nullptr;
    ENetAddress serverAddress{};
    std::array<uint32_t, 4> ticket{};
    bool recovering = false, solo = false;
    Clock::time_point recoveryStarted, lastAttempt, candidateSince;
    std::vector<uint8_t> outbound, previous;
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
    void beginRecovery() {
        if (!recovering)
            recoveryStarted = Clock::now();
        recovering = true;
        remote.reset(); // The new connection will replay any unconsumed frame.
        if (peer)
            enet_peer_reset(peer);
        peer = nullptr;
    }
    void continueAlone() {
        if (candidate) {
            enet_peer_disconnect(candidate, sessionExpired);
            candidate = nullptr;
        }
        recovering = false;
        solo = true;
    }
    void dialAgain() {
        beginRecovery();
        lastAttempt = Clock::now();
        // A fresh UDP endpoint prevents late disconnects on the old link
        // from tearing down the replacement while ENet is negotiating it.
        auto *replacement = openGuestSocket();
        if (!replacement)
            return;
        enet_host_destroy(socket);
        socket = replacement;
        peer = enet_host_connect(socket, &serverAddress, 1, resumeConnection);
    }
    void resumeMessage() {
        std::vector<uint8_t> data;
        append(data, resumePacket);
        for (auto part : ticket)
            append(data, part);
        append(data, cycle);
        send(data);
    }
    bool matchesTicket(std::span<const uint8_t> data) const {
        if (data.size() != 24 || word(data, 0) != resumePacket)
            return false;
        for (size_t i = 0; i < ticket.size(); ++i)
            if (word(data, i + 1) != ticket[i])
                return false;
        return true;
    }
    void replay(uint32_t otherCycle) {
        // Each side consumes a turn only after both have sent it. At most
        // one completed frame can be missing, even after repeated outages.
        if (otherCycle + 1 == cycle && !previous.empty())
            send(previous);
        else if (otherCycle != cycle && !(cycle + 1 == otherCycle && sent)) {
            failure = "Cannot resume at a different turn";
            return;
        }
        if (sent && otherCycle != cycle + 1)
            send(outbound);
        recovering = false;
        lastProgress = turnSentAt = Clock::now();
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
        if (!inLobby && !hosting && type == NETWORKPACKET_SENDGAMEINFO && data.size() == 44 &&
            word(data, 6) >= 1 && word(data, 6) <= 10 &&
            word(data, 5) < cityDifficultyNames.size() &&
            word(data, 4) <= uint32_t(MatchHouses::HarkonnenFirst) && word(data, 1) == protocol && word(data, 2) >= 1 && word(data, 2) <= 10) {
            for (size_t i = 0; i < ticket.size(); ++i)
                ticket[i] = word(data, 7 + i);
            map = static_cast<int>(word(data, 2));
            seed = word(data, 3);
            houses = static_cast<MatchHouses>(word(data, 4));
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

std::unique_ptr<MatchSession> MatchSession::host(int mission, uint16_t port, MatchHouses houses, CityDifficulty difficulty, int gameSpeed) {
    if (gameSpeed < 1 || gameSpeed > 10)
        throw std::invalid_argument("Network game speed must be between 1 and 10");
    if (static_cast<size_t>(difficulty) >= cityDifficultyNames.size())
        throw std::invalid_argument("Unknown city difficulty");
    if (mission < 1 || mission > 10)
        throw std::invalid_argument("Unknown city mission");
    auto session = std::unique_ptr<MatchSession>(new MatchSession(true));
    auto &net = *session->impl;
    ENetAddress address{ENET_HOST_ANY, port};
    // Keep a second slot for reconnect negotiation and lobby refusals.
    net.socket = enet_host_create(&address, 2, 1, 0, 0);
    if (!net.socket)
        throw std::runtime_error("Could not open the host port");
    net.socket->maximumPacketSize = (frameHeader + maxOrders * orderWords) * 4;
    net.socket->maximumWaitingData = 128 * 1024;
    net.gameSpeed = gameSpeed;
    net.map = mission;
    net.houses = houses;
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
    net.socket = openGuestSocket();
    if (!net.socket)
        throw std::runtime_error("Could not open the client socket");
    net.serverAddress = address;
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
                if (event.data == resumeConnection) {
                    if (n.candidate) {
                        enet_peer_disconnect(event.peer, NETWORKDISCONNECT_TIMEOUT);
                    } else if (n.running && !n.solo) {
                        n.candidate = event.peer;
                        n.candidateSince = Clock::now();
                    } else
                        enet_peer_disconnect(event.peer, sessionExpired);
                    break;
                }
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
                     {uint32_t(NETWORKPACKET_SENDGAMEINFO), protocol, uint32_t(n.map), n.seed, uint32_t(n.houses),
                      uint32_t(n.difficulty), uint32_t(n.gameSpeed)})
                    append(start, v);
                std::random_device random;
                for (auto &part : n.ticket) {
                    part = random();
                    append(start, part);
                }
                n.send(start);
                n.inLobby = true;
            } else if (n.recovering && event.peer == n.peer) {
                n.resumeMessage();
            }
            break;
        case ENET_EVENT_TYPE_RECEIVE: {
            std::span<const uint8_t> data(event.packet->data, event.packet->dataLength);
            if (event.peer == n.candidate) {
                n.candidate = nullptr;
                if (!n.solo && n.matchesTicket(data)) {
                    n.beginRecovery();
                    n.peer = event.peer;
                    n.resumeMessage();
                    n.replay(word(data, 5));
                } else {
                    enet_peer_disconnect(event.peer, sessionExpired);
                }
            } else if (event.peer == n.peer) {
                if (!n.hosting && n.recovering) {
                    if (n.matchesTicket(data))
                        n.replay(word(data, 5));
                    else
                        n.failure = "Invalid match resume reply";
                } else {
                    n.receive(data);
                }
            }
            enet_packet_destroy(event.packet);
            break;
        }
        case ENET_EVENT_TYPE_DISCONNECT:
            if (event.peer == n.candidate)
                n.candidate = nullptr;
            if (event.peer == n.peer) {
                n.peer = nullptr;
                if (n.hosting && !n.running) {
                    n.inLobby = n.ready = n.peerReady = false;
                    break;
                }
                if (n.running && (event.data == 0 || event.data == NETWORKDISCONNECT_TIMEOUT)) {
                    n.beginRecovery();
                    break;
                }
                if (n.hosting && n.houses == MatchHouses::Shared && event.data == NETWORKDISCONNECT_QUIT) {
                    n.continueAlone();
                    break;
                }
                switch (event.data) {
                case sessionExpired: n.failure = "Match is no longer available"; break;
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
    if (!n.failure.empty() || n.solo)
        return;
    const auto now = Clock::now();
    if (n.candidate && now - n.candidateSince > std::chrono::seconds(3)) {
        enet_peer_reset(n.candidate);
        n.candidate = nullptr;
    }
    if (n.recovering) {
        if (now - n.recoveryStarted > std::chrono::seconds(60)) {
            if (n.hosting && n.houses == MatchHouses::Shared)
                n.continueAlone();
            else
                n.failure = "Could not reconnect to the match";
        } else if (!n.hosting && now - n.lastAttempt >= std::chrono::seconds(3))
            n.dialAgain();
    } else if (n.running && n.sent && !n.remote) {
        if (n.hosting && now - n.lastProgress >= std::chrono::seconds(30))
            n.beginRecovery();
        else if (!n.hosting && now - n.lastProgress >= std::chrono::seconds(5))
            n.dialAgain();
    } else if (n.peer && !n.inLobby && !n.running && now - n.lastProgress > std::chrono::seconds(30)) {
        n.failure = "Peer timed out";
    }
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
    return started() && impl->solo;
}
bool MatchSession::reconnecting() const { return impl->recovering; }
void MatchSession::reconnect() {
    if (started() && !impl->hosting && !impl->recovering)
        impl->dialAgain();
}
bool MatchSession::waitingForPeer() const {
    return started() && impl->peer && impl->sent && !impl->remote &&
           Clock::now() - impl->turnSentAt >= std::chrono::seconds(1);
}
const std::string &MatchSession::error() const { return impl->failure; }
bool MatchSession::isHost() const { return impl->hosting; }
MatchHouses MatchSession::houses() const { return impl->houses; }
CityDifficulty MatchSession::difficulty() const { return impl->difficulty; }
int MatchSession::gameSpeed() const { return impl->gameSpeed; }
int MatchSession::mission() const { return impl->map; }
uint32_t MatchSession::seed() const { return impl->seed; }
uint32_t MatchSession::cycle() const { return impl->cycle; }
uint16_t MatchSession::port() const { return impl->socket->address.port; }

std::optional<std::array<PlayerOrders, 2>> MatchSession::exchange(PlayerOrders &pending, uint64_t digest) {
    auto &n = *impl;
    poll();
    if (!started() || n.recovering)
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
        n.outbound = std::move(data);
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
    n.previous = std::move(n.outbound);
    n.sent = false;
    ++n.cycle;
    return orders;
}
