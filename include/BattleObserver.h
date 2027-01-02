#pragma once

#include "Definitions.h"
#include "houses.h"

class GameMan;
class MapWidget;

// Only called from the SDL thread. Native GameMan remains authoritative.
namespace BattleObserver {
void reset() noexcept;
bool beginFrame() noexcept;
bool ownsInput() noexcept;
bool preserveCockpit() noexcept;
void finishFrame() noexcept;
void beforeBattleTick(GameMan& game, MapWidget* widget, bool eligible, bool& paused, bool campaign, HOUSETYPE house, int scenario) noexcept;
void present(GameMan& game, int centerX, int centerY, const ObjectMap& selection, int64_t pilot = -1, float heading = 0) noexcept;
}
