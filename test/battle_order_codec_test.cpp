#include "BattleOrderCodec.h"

#include <iostream>
#include <string>
#include <string_view>

int main()
{
    struct Example {
        std::string_view text;
        PlayerOrder expected;
    };
    const Example valid[] = {
        {"move 7 128 256", {OrderKind::Move, 7, 128, 256}},
        {"attack_ground 8 12 34", {OrderKind::ForceAttack, 8, 12, 34}},
        {"attack 42 99", {OrderKind::Attack, 42, 0, 0, 99}},
        {"stop 17", {OrderKind::Stop, 17}},
        {"build 22 3 4 5", {OrderKind::Build, 22, 3, 4, 5}},
        {"produce 10 2", {OrderKind::Produce, 10, 0, 0, 2}},
        {" \tmove\t4294967295 -2147483648 2147483647 \r",
         {OrderKind::Move, 4294967295u, -2147483647 - 1, 2147483647}},
        {"stop 0001", {OrderKind::Stop, 1}},
    };
    const std::string_view invalid[] = {
        "", " ", "tick 1 0 0 0", "pilot 1", "move_group 3 4 1 2",
        "cancel_training 1", "tax 0 1", "unknown 1", "stop", "stop -1",
        "stop +1", "stop 4294967296", "stop 1x", "stop 1 extra",
        "move 1 2", "move 1 2 3 4", "move 1 -2147483649 0",
        "move 1 2147483648 0", "move 1 2.0 3", "move 1 0x2 3",
        "attack 1 -2", "build 1 2 3", "produce 1 4294967296",
        "stop 1\nstop 2", std::string_view("stop 1\0", 7),
    };
    unsigned checks = 0;
    for (const auto& example : valid) {
        const auto got = BattleOrderCodec::decode(example.text);
        const auto& e = example.expected;
        ++checks;
        if (!got || got->kind != e.kind || got->object != e.object ||
            got->x != e.x || got->y != e.y || got->argument != e.argument) {
            std::cerr << "Failed to decode valid order: " << example.text << '\n';
            return 1;
        }
    }
    for (const auto text : invalid) {
        ++checks;
        if (BattleOrderCodec::decode(text)) {
            std::cerr << "Accepted invalid order: " << text << '\n';
            return 1;
        }
    }
    std::string oversized(BattleOrderCodec::maxCommandBytes + 1, ' ');
    oversized.replace(0, 6, "stop 1");
    ++checks;
    if (BattleOrderCodec::decode(oversized)) return 1;
    oversized.pop_back();
    ++checks;
    if (!BattleOrderCodec::decode(oversized)) return 1;
    std::cout << "Battle order codec: " << checks << " checks passed\n";
    return 0;
}
