#include "window.h"
#include <map>
#include <fstream>
#include <iostream>
#include <algorithm>

void ChooseEditorNoun(HWND hwnd) {
    std::map<std::string,int> names;
    for (int i=1; i<TEXT_BABA; ++i)
        if (GetElementDef(i).type==TYPE_OBJECT) names.emplace(GetElementName(i),i);
    HMENU menu=CreatePopupMenu();
    for (bool word : {false,true}) {
        HMENU group=CreatePopupMenu();
        AppendMenuA(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(group),word ? "Words" : "Objects");
        char letter=0;
        HMENU sub=nullptr;
        for (const auto& [name,id] : names) {
            if (name.front()!=letter) {
                letter=name.front();
                sub=CreatePopupMenu();
                AppendMenuA(group,MF_POPUP,reinterpret_cast<UINT_PTR>(sub),std::string(1,letter).c_str());
            }
            AppendMenuA(sub,MF_STRING,word ? GetElementDef(id).associatedId : id,name.c_str());
        }
    }
    POINT pt{12,12};
    ClientToScreen(hwnd,&pt);
    int chosen=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,hwnd,nullptr);
    DestroyMenu(menu);
    if (!chosen) return;
    auto it=std::find(editorPalette.begin(),editorPalette.end(),chosen);
    editorPaletteIdx=int(it-editorPalette.begin());
    if (it==editorPalette.end()) editorPalette.push_back(chosen);
    InvalidateRect(hwnd,nullptr,TRUE);
    if (hPaletteWnd) InvalidateRect(hPaletteWnd,nullptr,TRUE);
}

// Symbols are local to each saved map. Reserve traditional symbols first.
static bool BuildLegend(std::map<char,std::string>& legend, std::map<int,char>& symbols) {
    for (const auto& cell : currentState.grid) {
        if (cell.objects.empty()) continue;
        int e=cell.objects.back().element;
        if (symbols.count(e)) continue;
        char c=GetDefaultChar(e);
        symbols[e]=c;
        if (c) legend[c]=GetElementName(e);
    }
    for (auto& [element,ch] : symbols) {
        if (ch) continue;
        for (char c='!'; c<='~'; ++c) {
            if (std::string(R"(.=\"'[])").find(c)!=std::string::npos || legend.count(c)) continue;
            ch=c;
            legend[c]=GetElementName(element);
            break;
        }
        if (!ch) return false;
    }
    return true;
}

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

    std::map<char, std::string> legend;
    std::map<int, char> elemToChar;
    if (!BuildLegend(legend,elemToChar)) {
        std::cerr << "Too many distinct tiles for a single-character legend.\n";
        return;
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

bool SaveLevelToFile(const char* filename) {
    std::map<char, std::string> legend;
    std::map<int, char> elemToChar;
    if (!BuildLegend(legend,elemToChar)) return false;
    std::ofstream out(filename);
    if (!out) return false;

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
    return bool(out);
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
