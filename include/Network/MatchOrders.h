#pragma once
#include "Network/MatchSession.h"
class GameMan;
bool applyPlayerOrder(GameMan& game, const PlayerOrder& order);
uint64_t matchStateDigest(GameMan& game);
uint64_t matchContentDigest(int mission);
uint64_t matchContentDigest(int mission, int gameSpeed);
