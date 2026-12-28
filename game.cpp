#include "game.h"
#include "definitions.h"
#include "movement.h"
#include <algorithm>

// --- GLOBALS ---
GameState currentState;
GameState initialLevelState;
int initialWidth = 20;
int initialHeight = 12;
std::vector<GameState> undoStack;
int currentWidth = 20;
int currentHeight = 12;
int currentLevelIndex = 0;
bool isEditorMode = false;
int editorPaletteIdx = 0;
std::vector<int> editorPalette = {
    WALL, BABA, FLAG, ROCK, WATER, SKULL, LAVA,
    TEXT_BABA, TEXT_FLAG, TEXT_WALL, TEXT_ROCK, TEXT_WATER, TEXT_SKULL, TEXT_LAVA,
    TEXT_IS, TEXT_YOU, TEXT_WIN, TEXT_STOP, TEXT_PUSH, TEXT_SINK, TEXT_DEFEAT, TEXT_HOT, TEXT_MELT,
    JELLY, CRAB, COG, KEY, DOOR, TEXT_JELLY, TEXT_CRAB, TEXT_COG, TEXT_KEY, TEXT_DOOR,
    TEXT_OPEN, TEXT_SHUT, TEXT_AND
};

GameState MakeMove(const GameState& state, int dx, int dy, std::vector<CollisionEvent>* events) {
    GameState newState = state;
    DoMove(newState, dx, dy, false, events);
    ParseRules(newState);
    ProcessTransformations(newState);
    ParseRules(newState); // Re-parse to update properties for transformed objects
    ProcessInteractions(newState, events);
    ParseRules(newState); // Re-parse rules in case text was destroyed
    CheckWin(newState);
    return newState;
}

// --- OPTIMIZED SERIALIZATION ---
std::string SerializeState(const GameState& s) {
    std::string res;
    res.reserve(currentWidth * currentHeight * 2);

    for(auto& cell : s.grid) {
        if (cell.objects.empty()) {
            res += (char)255;
        } else {
            // Keep empty cells compact. Each occupied cell contains pairs
            // of bytes, high byte first so neither delimiter starts an ID.
            static_assert(ELEMENT_COUNT < 254*256);
            for(auto& o : cell.objects) {
                res += char(o.element >> 8);
                res += char(o.element & 255);
            }
            res += (char)254;
        }
    }
    return res;
}

void ResizeGrid(int newW, int newH) {
    if (newW < 1 || newH < 1) return;
    std::vector<Cell> newGrid(newW * newH);

    for (int y = 0; y < (std::min)(currentHeight, newH); y++) {
        for (int x = 0; x < (std::min)(currentWidth, newW); x++) {
            newGrid[y * newW + x] = currentState.grid[y * currentWidth + x];
        }
    }

    currentState.grid = newGrid;
    currentWidth = newW;
    currentHeight = newH;
    ParseRules(currentState);
}
