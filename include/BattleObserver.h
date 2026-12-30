#pragma once

class GameMan;

// Only called from the SDL thread. Observers never issue simulation orders.
namespace BattleObserver {
void reset() noexcept;
void present(GameMan& game, int centerX, int centerY) noexcept;
}
