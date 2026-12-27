#pragma once
#include "../game.h"

std::vector<bool> GetReachableCells(const GameState& state, const std::vector<std::pair<int, int>>& starts);
std::vector<bool> GetAccessibleCells(const std::vector<bool>& reachable);
std::pair<int, int> FindPlayerPos(const GameState& state);
std::vector<std::pair<int, int>> FindAllPlayerPos(const GameState& state);
std::string GetWalkPath(const GameState& state, int sx, int sy, int ex, int ey);
void TeleportPlayer(GameState& state, int sx, int sy, int ex, int ey);
void CanonicalizeState(GameState& state);
std::vector<bool> GetPushableReach(const GameState& state, int bx, int by);
