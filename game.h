#pragma once
#include <vector>
#include <string>
#include <windows.h> 
#include <utility>
#include "constants.h"
#include "definitions.h"

// --- STRUCTS ---
struct Object { 
    int element; 
};

struct Cell { 
    std::vector<Object> objects; 
};

struct GameState {
    // FLAT GRID: Access via [y * width + x]
    std::vector<Cell> grid; 
    bool hasWon = false;
    unsigned short propertyMap[ELEMENT_COUNT] = {};
    std::vector<std::pair<int, int>> transformRules;
};

// --- GLOBALS ---
extern GameState currentState;
extern GameState initialLevelState;
extern int initialWidth;
extern int initialHeight;
extern std::vector<GameState> undoStack;
extern int currentWidth;
extern int currentHeight;
extern int currentLevelIndex;
extern bool isEditorMode;
extern int editorPaletteIdx;
extern std::vector<int> editorPalette;

inline Cell& GetCell(GameState& state, int x, int y) {
    return state.grid[y * currentWidth + x];
}

inline const Cell& GetCell(const GameState& state, int x, int y) {
    return state.grid[y * currentWidth + x];
}

// --- FUNCTIONS ---

// Helper
bool HasProp(const GameState& state, int e, PropFlags f);

// Core Engine
void ParseRules(GameState& state);
void ProcessTransformations(GameState& state);
struct CollisionEvent { int cell, first, second; bool unlock = false; };
inline bool UnlockPair(const GameState& s, int a, int b) {
    return ((s.propertyMap[a] & P_OPEN) && (s.propertyMap[b] & P_SHUT)) ||
           ((s.propertyMap[a] & P_SHUT) && (s.propertyMap[b] & P_OPEN));
}
void ProcessInteractions(GameState& state, std::vector<CollisionEvent>* events = nullptr);
void CheckWin(GameState& state);
GameState MakeMove(const GameState& state, int dx, int dy, std::vector<CollisionEvent>* events = nullptr);
std::string SerializeState(const GameState& s);
int GridWidth(const std::vector<std::string>& rows);
void LoadLevel(int idx, HWND hwnd);
void ResizeGrid(int newWidth, int newHeight);
