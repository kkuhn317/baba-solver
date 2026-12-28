#ifndef MOVEMENT_H
#define MOVEMENT_H

#include "game.h"

// --- FUNCTIONS ---
bool CanMove(const GameState& state, int x, int y, int dx, int dy);
void DoMove(GameState& state, int dx, int dy, bool recordUndo = true,
            std::vector<CollisionEvent>* events = nullptr);

#endif
