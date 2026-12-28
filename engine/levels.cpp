#include "../game.h"
#include <algorithm>
#include "../levels.h"
#include "campaign.h"
#include <filesystem>
#include <fstream>

std::vector<LevelDef> levels;

void InitLevels() {
    LoadNounCatalog(LR"(C:\Program Files (x86)\Steam\steamapps\common\Baba Is You)");
    namespace fs = std::filesystem;
    std::vector<std::string> paths;

    if (fs::exists("levels") && fs::is_directory("levels")) {
        for (const auto& entry : fs::directory_iterator("levels")) {
            if (entry.path().extension() == ".txt") {
                paths.push_back(entry.path().string());
            }
        }
    }

    std::sort(paths.begin(), paths.end());

    for (const auto& path : paths) {
        LevelDef def;
        std::ifstream in(path);
        if (!in) continue;

        std::string line;
        bool readingGrid = false;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            if (line.back() == '\r') line.pop_back();
            if (line == "[GRID]") { readingGrid = true; continue; }
            if (line == "[LEGEND]") { readingGrid = false; continue; }

            if (!readingGrid) {
                size_t eq = line.find('=');
                if (eq != std::string::npos) {
                    def.legend[line[0]] = line.substr(eq + 1);
                }
            } else {
                def.layout.push_back(line);
            }
        }
        if (!def.layout.empty()) levels.push_back(def);
    }
}

// --- LOAD LEVELS ---
int GridWidth(const std::vector<std::string>& rows) {
    size_t width = 0;
    for (const auto& row : rows) width = (std::max)(width, row.size());
    return static_cast<int>(width);
}

void LoadLevel(int idx, HWND hwnd) {
    if (levels.empty()) return;
    if (idx < 0 || idx >= levels.size()) idx = 0;
    currentLevelIndex = idx;

    const auto& levelDef = levels[idx];
    const auto& mapData = levelDef.layout;

    currentHeight = levelDef.height ? levelDef.height : static_cast<int>(mapData.size());
    currentWidth = levelDef.width ? levelDef.width : GridWidth(mapData);
    initialWidth = currentWidth;
    initialHeight = currentHeight;

    initialLevelState.grid.clear();
    initialLevelState.grid.resize(initialWidth * initialHeight);

    // Build local lookup
    std::map<char, int> charToElem;
    for(const auto& kv : levelDef.legend) charToElem[kv.first] = ElementFromString(kv.second);

    initialLevelState.hasWon = false;
    undoStack.clear();

    for (auto [index, element] : levelDef.objects)
        initialLevelState.grid[index].objects.push_back({element});
    for(int y=0; y<static_cast<int>(mapData.size()); y++) {
        for(int x=0; x<static_cast<int>(mapData[y].size()); x++) {
            int elem = charToElem.count(mapData[y][x]) ? charToElem[mapData[y][x]] : EMPTY;
            if (elem != EMPTY) {
                GetCell(initialLevelState, x, y).objects.push_back({elem});
            }
        }
    }
    currentState = initialLevelState;
    ParseRules(currentState);
    CheckWin(currentState);

    if (hwnd) {
        int newWidth = currentWidth * 40 + 20;
        int newHeight = currentHeight * 40 + 40 + CONTROL_BAR_HEIGHT;
        SetWindowPos(hwnd, NULL, 0, 0, newWidth, newHeight, SWP_NOMOVE | SWP_NOZORDER);
    }
}
