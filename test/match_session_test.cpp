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
    // Cut the transport at each possible lockstep boundary. Keep a newer
    // order queued behind the in-flight order on the lagging peer.
    for (auto *leader : {host.get(), guest.get(), static_cast<MatchSession *>(nullptr)}) {
        auto *lagger = leader == host.get() ? guest.get() : host.get();
        const auto turn = host->cycle();
        PlayerOrders h{{OrderKind::Tax, 10}}, g{{OrderKind::Police, 11}};
        auto input = [&](MatchSession *seat) -> PlayerOrders & { return seat == host.get() ? h : g; };
        auto verify = [&](const auto &orders) {
            if (orders[0].size() != 1 || orders[0][0].object != 10 ||
                orders[1].size() != 1 || orders[1][0].object != 11)
                throw std::runtime_error("resumed turn changed its orders");
        };
        if (lagger->exchange(input(lagger), turn))
            throw std::runtime_error("unexpected early turn");
        input(lagger).push_back({OrderKind::Stop, 12});
        if (leader) {
            std::optional<std::array<PlayerOrders, 2>> done;
            while (!(done = leader->exchange(input(leader), turn)))
                wait();
            verify(*done);
            if (leader->exchange(input(leader), turn + 1))
                throw std::runtime_error("peer advanced two turns ahead");
        }
        guest->reconnect();
        if (!guest->reconnecting())
            throw std::runtime_error("guest did not enter recovery");
        while (host->cycle() < turn + 2 || guest->cycle() < turn + 2) {
            for (auto *seat : {host.get(), guest.get()}) {
                if (!seat->error().empty())
                    throw std::runtime_error(seat->error());
                const auto at = seat->cycle();
                if (at >= turn + 2) {
                    seat->poll();
                    continue;
                }
                if (auto orders = seat->exchange(input(seat), at)) {
                    if (at == turn)
                        verify(*orders);
                    else {
                        const unsigned slot = lagger == host.get() ? 0 : 1;
                        if ((*orders)[slot].size() != 1 || (*orders)[slot][0].object != 12 ||
                            !(*orders)[1 - slot].empty())
                            throw std::runtime_error("queued order lost or replayed twice");
                    }
                }
            }
            wait();
        }
    }
    // Restart the host on the same port. A previous guest resuming its old
    // match must leave the newly admitted guest and its match untouched.
    const auto port = host->port();
    auto previousGuest = std::move(guest);
    host.reset();
    host = MatchSession::host(7, port, true);
    guest = MatchSession::join("127.0.0.1", port);
    joinLobby();
    guest->confirmReady(42);
    host->confirmReady(42);
    while (!guest->started() || !host->started()) {
        host->poll();
        guest->poll();
        wait();
    }
    previousGuest->reconnect();
    while (previousGuest->error().empty()) {
        host->poll();
        guest->poll();
        previousGuest->poll();
        wait();
    }
    if (previousGuest->error() != "Match is no longer available" || !host->started() || !guest->started())
        throw std::runtime_error("stale reconnect: " + previousGuest->error() + " / active host: " + host->error() + " / active guest: " + guest->error());
    first.reset();
    second.reset();
    while (!first || !second) {
        if (!first)
            first = host->exchange(hostOrders, 91);
        if (!second)
            second = guest->exchange(guestOrders, 91);
        wait();
    }
    while (host->error().empty() || guest->error().empty()) {
        host->exchange(hostOrders, 912);
        guest->exchange(guestOrders, 913);
        wait();
    }
    if (host->cycle() != 1 || guest->cycle() != 1 ||
        host->error() != "Simulation mismatch on turn 1" || host->error() != guest->error())
        throw std::runtime_error("peers did not reject the mismatched turn");

    // Regression checks for commanderHouse mapping, HarkonnenFirst host config,
    // custom gameSpeed/Brutal difficulty, and order argument/empty-order round-trips.
    if (commanderHouse(MatchHouses::Shared, 0) != HOUSE_ATREIDES ||
        commanderHouse(MatchHouses::Shared, 1) != HOUSE_ATREIDES ||
        commanderHouse(MatchHouses::AtreidesFirst, 0) != HOUSE_ATREIDES ||
        commanderHouse(MatchHouses::AtreidesFirst, 1) != HOUSE_HARKONNEN ||
        commanderHouse(MatchHouses::HarkonnenFirst, 0) != HOUSE_HARKONNEN ||
        commanderHouse(MatchHouses::HarkonnenFirst, 1) != HOUSE_ATREIDES)
        throw std::runtime_error("commanderHouse mapped slot to wrong house");

    guest.reset();
    host.reset();
    host = MatchSession::host(9, 0, MatchHouses::HarkonnenFirst, CityDifficulty::Brutal, 7);
    guest = MatchSession::join("127.0.0.1", host->port());
    joinLobby();
    if (!host->isHost() || guest->isHost() ||
        guest->houses() != MatchHouses::HarkonnenFirst ||
        guest->difficulty() != CityDifficulty::Brutal ||
        guest->gameSpeed() != 7 || guest->mission() != 9 || !guest->duel())
        throw std::runtime_error("HarkonnenFirst / Brutal / gameSpeed settings lost in lobby");
    guest->confirmReady(99);
    host->confirmReady(99);
    while (!host->started() || !guest->started()) {
        host->poll();
        guest->poll();
        wait();
    }
    PlayerOrders hArg{{OrderKind::ForceAttack, 77, 10, 20, 3}, {OrderKind::MatchSpeed, 0, 0, 0, 7}};
    PlayerOrders gArg{{OrderKind::Formation, 88, 30, 40, 2}, {OrderKind::MatchPause, 0, 0, 0, 1}};
    first.reset();
    second.reset();
    while (!first || !second) {
        if (!first)
            first = host->exchange(hArg, 12345);
        if (!second)
            second = guest->exchange(gArg, 12345);
        wait();
    }
    for (const auto *result : {&*first, &*second}) {
        if ((*result)[0].size() != 2 || (*result)[1].size() != 2 ||
            (*result)[0][0].kind != OrderKind::ForceAttack || (*result)[0][0].argument != 3 ||
            (*result)[0][1].kind != OrderKind::MatchSpeed || (*result)[0][1].argument != 7 ||
            (*result)[1][0].kind != OrderKind::Formation || (*result)[1][0].argument != 2 ||
            (*result)[1][1].kind != OrderKind::MatchPause || (*result)[1][1].argument != 1)
            throw std::runtime_error("order kind or argument corrupted in lockstep exchange");
    }
    PlayerOrders hEmpty, gEmpty;
    first.reset();
    second.reset();
    while (!first || !second) {
        if (!first)
            first = host->exchange(hEmpty, 67890);
        if (!second)
            second = guest->exchange(gEmpty, 67890);
        wait();
    }
    if (!(*first)[0].empty() || !(*first)[1].empty() ||
        !(*second)[0].empty() || !(*second)[1].empty() ||
        host->cycle() != 2 || guest->cycle() != 2)
        throw std::runtime_error("empty lockstep turn did not advance cleanly");
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
