#pragma once
#include "Network/MatchSession.h"
#include "Point.h"
class GameMan;
class MapClass;
class UnitClass;
bool moveUnitGroup(MapClass& map, SPoint destination, std::vector<UnitClass*> units);
bool applyPlayerOrder(GameMan& game, const PlayerOrder& order);
uint64_t matchStateDigest(GameMan& game);
uint64_t matchContentDigest(int mission);
uint64_t matchContentDigest(int mission, int gameSpeed);
