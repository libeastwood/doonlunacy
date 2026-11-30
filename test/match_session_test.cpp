#include "Network/MatchSession.h"
#include <chrono>
#include <iostream>
#include <thread>
#include <stdexcept>

int main() try {
    auto host = MatchSession::host(7, 0, true, CityDifficulty::Hard);
    auto guest = MatchSession::join("127.0.0.1", host->port());
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    auto wait = [&] {
        if (std::chrono::steady_clock::now() >= deadline)
            throw std::runtime_error("ENet turn timed out");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    auto joinLobby = [&] {
        while (!host->inLobby() || !guest->inLobby()) {
            host->poll();
            guest->poll();
            wait();
        }
    };
    auto checkFull = [&] {
        auto extra = MatchSession::join("127.0.0.1", host->port());
        while (extra->error().empty()) {
            host->poll();
            guest->poll();
            extra->poll();
            wait();
        }
        if (extra->error() != "Game is full" || !host->error().empty() || !guest->error().empty())
            throw std::runtime_error("extra guest did not receive an isolated lobby refusal");
    };
    joinLobby();
    guest->confirmReady(0x100000007ULL);
    host->confirmReady(0x200000007ULL);
    while (guest->error().empty() || !host->rejectedContent()) {
        host->poll();
        guest->poll();
        wait();
    }
    if (guest->error() != "Map or Python rules differ" || host->started() || host->inLobby() || !host->error().empty())
        throw std::runtime_error("incompatible guest entered the match or closed the host");
    guest = MatchSession::join("127.0.0.1", host->port());
    joinLobby();
    checkFull();
    host->confirmReady(42);
    while (!guest->peerReady()) {
        host->poll();
        guest->poll();
        wait();
    }
    if (guest->started() || host->started())
        throw std::runtime_error("one player started the match");
    guest.reset();
    while (host->inLobby()) {
        host->poll();
        wait();
    }
    guest = MatchSession::join("127.0.0.1", host->port());
    joinLobby();
    if (guest->difficulty() != CityDifficulty::Hard)
        throw std::runtime_error("replacement guest lost host difficulty");
    if (host->localReady() || guest->peerReady())
        throw std::runtime_error("new guest inherited old readiness");
    guest->confirmReady(42);
    while (!host->peerReady()) {
        host->poll();
        guest->poll();
        wait();
    }
    host->confirmReady(42);
    while (!host->started() || !guest->started()) {
        host->poll();
        guest->poll();
        wait();
    }
    if (host->seed() != guest->seed() || guest->mission() != 7 || !guest->duel())
        throw std::runtime_error("incorrect game setup");
    checkFull();
    PlayerOrders hostOrders{{OrderKind::Build, 20, 6, 3, 1}}, guestOrders{{OrderKind::Move, 41, 123, 456}};
    std::optional<std::array<PlayerOrders, 2>> first, second;
    while (!first || !second) {
        if (!first)
            first = host->exchange(hostOrders, 91);
        if (!second)
            second = guest->exchange(guestOrders, 91);
        wait();
    }
    for (const auto *result : {&*first, &*second})
        if ((*result)[0].size() != 1 || (*result)[1].size() != 1 || (*result)[0][0].object != 20 ||
            (*result)[1][0].x != 123 || (*result)[1][0].y != 456)
            throw std::runtime_error("orders lost or delivered to wrong player");
    while (host->error().empty() || guest->error().empty()) {
        host->exchange(hostOrders, 912);
        guest->exchange(guestOrders, 913);
        wait();
    }
    return host->cycle() == 1 && guest->cycle() == 1 ? 0 : 1;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
