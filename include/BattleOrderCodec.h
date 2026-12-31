#pragma once

#include "Network/MatchSession.h"

#include <charconv>
#include <string_view>
#include <system_error>

// Shared text grammar for tactical presentation clients. Decoding is pure:
// GameMan / applyPlayerOrder remain responsible for ownership, visibility,
// map bounds and the current simulation state.
namespace BattleOrderCodec {
inline constexpr size_t maxCommandBytes = 128;

inline std::optional<OrderKind> kind(std::string_view verb)
{
    if (verb == "move") return OrderKind::Move;
    if (verb == "attack_ground") return OrderKind::ForceAttack;
    if (verb == "attack") return OrderKind::Attack;
    if (verb == "stop") return OrderKind::Stop;
    if (verb == "build") return OrderKind::Build;
    if (verb == "produce") return OrderKind::Produce;
    return std::nullopt;
}

inline std::string_view token(std::string_view& input)
{
    constexpr std::string_view spaces = " \t\r";
    const auto start = input.find_first_not_of(spaces);
    if (start == std::string_view::npos) {
        input = {};
        return {};
    }
    input.remove_prefix(start);
    const auto end = input.find_first_of(spaces);
    const auto result = input.substr(0, end);
    input.remove_prefix(result.size());
    return result;
}

template<class Integer>
inline bool integer(std::string_view& input, Integer& value)
{
    const auto word = token(input);
    if (word.empty()) return false;
    const auto end = word.data() + word.size();
    const auto parsed = std::from_chars(word.data(), end, value);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

inline std::optional<PlayerOrder> decode(std::string_view input)
{
    if (input.size() > maxCommandBytes) return std::nullopt;
    const auto type = kind(token(input));
    if (!type) return std::nullopt;
    PlayerOrder order{*type};
    if (!integer(input, order.object)) return std::nullopt;
    switch (*type) {
    case OrderKind::Move:
    case OrderKind::ForceAttack:
        if (!integer(input, order.x) || !integer(input, order.y)) return std::nullopt;
        break;
    case OrderKind::Attack:
    case OrderKind::Produce:
        if (!integer(input, order.argument)) return std::nullopt;
        break;
    case OrderKind::Build:
        if (!integer(input, order.x) || !integer(input, order.y) ||
            !integer(input, order.argument)) return std::nullopt;
        break;
    case OrderKind::Stop:
        break;
    default:
        return std::nullopt;
    }
    if (!token(input).empty()) return std::nullopt;
    return order;
}
} // namespace BattleOrderCodec
