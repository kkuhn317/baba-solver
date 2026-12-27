#include "window.h"
#include <map>
#include <fstream>
#include <iostream>

LRESULT CALLBACK PaletteProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        HBRUSH bgBrush = CreateSolidBrush(RGB(30, 30, 30));
        RECT rc; GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, bgBrush);
        DeleteObject(bgBrush);

        int cols = 4;
        for (size_t i = 0; i < editorPalette.size(); i++) {
            int x = (int)i % cols;
            int y = (int)i / cols;

            COLORREF bg, txt;
            const char* t;
            bool transp;
            GetDrawParams(editorPalette[i], bg, txt, t, transp);
            DrawRect(hdc, x, y, bg, t, txt, transp);

            if ((int)i == editorPaletteIdx) {
                HPEN pen = CreatePen(PS_SOLID, 3, RGB(255, 255, 0));
                HGDIOBJ old = SelectObject(hdc, pen);
                SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, x * TILE_SIZE, y * TILE_SIZE, (x + 1) * TILE_SIZE, (y + 1) * TILE_SIZE);
                SelectObject(hdc, old);
                DeleteObject(pen);
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = LOWORD(lParam) / TILE_SIZE;
        int y = HIWORD(lParam) / TILE_SIZE;
        int cols = 4;
        int idx = y * cols + x;
        if (idx >= 0 && idx < (int)editorPalette.size()) {
            editorPaletteIdx = idx;
            InvalidateRect(hwnd, NULL, TRUE);
            HWND hMain = GetWindow(hwnd, GW_OWNER);
            if(hMain) InvalidateRect(hMain, NULL, TRUE);
        }
        return 0;
    }
    case WM_CLOSE:
        ShowWindow(hwnd, SW_HIDE);
        return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

void ExportLevel() {
    std::cout << "\n--- EXPORTED LEVEL DATA ---" << std::endl;

    // 1. Build Legend
    std::map<char, std::string> legend;
    std::map<int, char> elemToChar;

    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            Cell& c = GetCell(currentState, x, y);
            if(!c.objects.empty()) {
                int e = c.objects.back().element;
                if(elemToChar.find(e) == elemToChar.end()) {
                    char ch = GetDefaultChar(e);
                    elemToChar[e] = ch;
                    legend[ch] = GetElementName(e);
                }
            }
        }
    }

    std::cout << "{ {";
    for(auto& kv : legend) std::cout << "{'" << kv.first << "',\"" << kv.second << "\"}, ";
    std::cout << "},\n{" << std::endl;

    for(int y=0; y<currentHeight; y++) {
        std::cout << "    \"";
        for(int x=0; x<currentWidth; x++) {
            Cell& c = GetCell(currentState, x, y);
            if(c.objects.empty()) std::cout << ".";
            else std::cout << elemToChar[c.objects.back().element];
        }
        std::cout << "\"," << std::endl;
    }
    std::cout << "} }" << std::endl;
}

void SaveLevelToFile(const char* filename) {
    std::ofstream out(filename);
    if (!out) return;

    // 1. Build Legend
    std::map<char, std::string> legend;
    std::map<int, char> elemToChar;

    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            Cell& c = GetCell(currentState, x, y);
            if(!c.objects.empty()) {
                int e = c.objects.back().element;
                if(elemToChar.find(e) == elemToChar.end()) {
                    char ch = GetDefaultChar(e);
                    elemToChar[e] = ch;
                    legend[ch] = GetElementName(e);
                }
            }
        }
    }

    out << "[LEGEND]\n";
    for(auto& kv : legend) out << kv.first << "=" << kv.second << "\n";

    out << "[GRID]\n";
    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            Cell& c = GetCell(currentState, x, y);
            if(c.objects.empty()) out << ".";
            else out << elemToChar[c.objects.back().element];
        }
        out << "\n";
    }
    out.close();
}

void LoadLevelFromFile(const char* filename, HWND hwnd) {
    std::ifstream in(filename);
    if (!in) return;

    std::vector<std::string> gridLines;
    std::map<char, int> charToElem;
    std::string line;
    bool readingGrid = false;

    while(std::getline(in, line)) {
        if(line.empty()) continue;
        if(line == "[GRID]") { readingGrid = true; continue; }
        if(line == "[LEGEND]") { readingGrid = false; continue; }

        if(!readingGrid) {
            size_t eq = line.find('=');
            if(eq != std::string::npos) {
                char key = line[0];
                std::string name = line.substr(eq+1);
                charToElem[key] = ElementFromString(name);
            }
        } else {
            gridLines.push_back(line);
        }
    }
    in.close();
    if(gridLines.empty()) return;

    currentHeight = (int)gridLines.size();
    currentWidth = GridWidth(gridLines);
    currentState.grid.clear();
    currentState.grid.resize(currentWidth * currentHeight);
    currentState.hasWon = false;
    undoStack.clear();

    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            if (x < (int)gridLines[y].size()) {
                char c = gridLines[y][x];
                int elem = charToElem.count(c) ? charToElem[c] : EMPTY;
                if (elem != EMPTY) GetCell(currentState, x, y).objects.push_back({elem});
            }
        }
    }
    ParseRules(currentState);
    CheckWin(currentState);

    int newWidth = currentWidth * TILE_SIZE + 20;
    int newHeight = currentHeight * TILE_SIZE + 40 + CONTROL_BAR_HEIGHT;
    SetWindowPos(hwnd, NULL, 0, 0, newWidth, newHeight, SWP_NOMOVE | SWP_NOZORDER);
}
