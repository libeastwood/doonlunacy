#pragma once

#include "Campaign.h"
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Values 0 and 1 retain the original co-op and versus wire formats.
enum class MatchHouses : uint32_t { Shared = 0, AtreidesFirst = 1, HarkonnenFirst = 2 };

inline HOUSETYPE commanderHouse(MatchHouses houses, unsigned slot) {
    if (houses == MatchHouses::HarkonnenFirst)
        return slot == 0 ? HOUSE_HARKONNEN : HOUSE_ATREIDES;
    if (houses == MatchHouses::AtreidesFirst && slot == 1)
        return HOUSE_HARKONNEN;
    return HOUSE_ATREIDES;
}

enum class OrderKind : uint32_t { Move, ForceAttack, Attack, Formation, Stop, Build, Produce, Deploy, Tax, Police, Ready, MatchPause, MatchSpeed };

struct PlayerOrder {
    OrderKind kind;
    uint32_t object = 0;
    int32_t x = 0, y = 0;
    uint32_t argument = 0;
};
using PlayerOrders = std::vector<PlayerOrder>;

class MatchSession {
public:
    static constexpr uint16_t defaultPort = 28747;
    static constexpr size_t maxOrders = 512;
    static std::unique_ptr<MatchSession> host(int mission, uint16_t port = defaultPort, MatchHouses houses = MatchHouses::Shared,
                                              CityDifficulty difficulty = CityDifficulty::Easiest, int gameSpeed = 4);
    static std::unique_ptr<MatchSession> host(int mission, uint16_t port, bool duel,
                                              CityDifficulty difficulty = CityDifficulty::Easiest, int gameSpeed = 4) {
        return host(mission, port, duel ? MatchHouses::AtreidesFirst : MatchHouses::Shared, difficulty, gameSpeed);
    }
    static std::unique_ptr<MatchSession> join(const std::string& address, uint16_t port = defaultPort);
    ~MatchSession();
    MatchSession(const MatchSession&) = delete;
    void poll();
    bool inLobby() const;
    bool localReady() const;
    bool peerReady() const;
    void confirmReady(uint64_t contentDigest);
    bool rejectedContent() const;
    bool started() const;
    bool waitingForPeer() const;
    bool continuingAlone() const;
    bool reconnecting() const;
    void reconnect();
    const std::string& error() const;
    int mission() const;
    bool isHost() const;
    MatchHouses houses() const;
    bool duel() const { return houses() != MatchHouses::Shared; }
    CityDifficulty difficulty() const;
    int gameSpeed() const;
    uint32_t seed() const;
    uint32_t cycle() const;
    uint16_t port() const;
    std::optional<std::array<PlayerOrders, 2>> exchange(PlayerOrders& pending, uint64_t digest);

private:
    explicit MatchSession(bool host);
    struct Impl;
    std::unique_ptr<Impl> impl;
};
