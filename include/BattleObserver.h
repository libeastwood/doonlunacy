#pragma once

#include "Definitions.h"

class GameMan;

// Only called from the SDL thread. Native GameMan remains authoritative.
namespace BattleObserver {
void reset() noexcept;
bool beginFrame() noexcept;
bool ownsInput() noexcept;
void finishFrame() noexcept;
void beforeBattleTick(GameMan& game, bool eligible) noexcept;
void present(GameMan& game, int centerX, int centerY, const ObjectMap& selection) noexcept;
}
