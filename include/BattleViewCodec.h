#pragma once
#include "BattleOrderCodec.h"
#include <vector>
#include <set>

namespace BattleViewCodec {
inline constexpr size_t maxBytes = 1024;
inline constexpr size_t maxSelection = 64;
struct View {
    int x = 0, y = 0;
    std::vector<uint32_t> selection;
};
inline std::optional<View> decode(std::string_view input)
{
    if (input.size() > maxBytes) return std::nullopt;
    View view;
    unsigned count = 0;
    if (!BattleOrderCodec::integer(input, view.x) ||
        !BattleOrderCodec::integer(input, view.y) ||
        !BattleOrderCodec::integer(input, count) ||
        view.x < 0 || view.y < 0 || view.x > 32767 || view.y > 32767 ||
        count > maxSelection) return std::nullopt;
    std::set<uint32_t> unique;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t id;
        if (!BattleOrderCodec::integer(input, id) || !unique.insert(id).second)
            return std::nullopt;
        view.selection.push_back(id);
    }
    if (!BattleOrderCodec::token(input).empty()) return std::nullopt;
    return view;
}
}
