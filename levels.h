#ifndef LEVELS_H
#define LEVELS_H

#include <vector>
#include <string>
#include <map>

// --- LEVEL DATA ---
struct LevelDef {
    std::map<char, std::string> legend;
    std::vector<std::string> layout;
    std::string title;
    int width = 0, height = 0;
    std::vector<std::pair<int, int>> objects; // flat cell index, element (one per layer)
    std::vector<std::pair<int, int>> scenery; // static background, outside the solver state
    struct Colors { unsigned long normal, active; };
    std::map<int, Colors> colors; // EMPTY holds the board background
};

extern std::vector<LevelDef> levels;
void InitLevels();

#endif
