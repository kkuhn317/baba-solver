#include "window.h"
#include "playback.h"
#include "../levels.h"
#include "../engine/sentences.h"
#include <cstring>

void DrawRect(HDC hdc, int x, int y, COLORREF bgColor, const char* text, COLORREF textColor, bool transparent) {
    if (!transparent) {
        HBRUSH brush = CreateSolidBrush(bgColor);
        RECT rect = { x * TILE_SIZE, y * TILE_SIZE, (x + 1) * TILE_SIZE, (y + 1) * TILE_SIZE };
        FillRect(hdc, &rect, brush);
        DeleteObject(brush);
    }
    if (text) {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, textColor);

        size_t len = strlen(text);
        if (len > 6) {
            int split = int((len+1)/2);
            HFONT compactFont = CreateFontA(-12,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,"Segoe UI");
            auto old = SelectObject(hdc,compactFont);
            RECT line{x*TILE_SIZE,y*TILE_SIZE,(x+1)*TILE_SIZE,y*TILE_SIZE+TILE_SIZE/2};
            DrawTextA(hdc,text,split,&line,DT_SINGLELINE|DT_CENTER|DT_BOTTOM);
            OffsetRect(&line,0,TILE_SIZE/2);
            DrawTextA(hdc,text+split,-1,&line,DT_SINGLELINE|DT_CENTER|DT_TOP);
            SelectObject(hdc,old);
            DeleteObject(compactFont);
        } else if (len == 6) {
            std::string s(text);
            std::string l1 = s.substr(0, 3);
            std::string l2 = s.substr(3);
            TextOutA(hdc, x * TILE_SIZE + 4, y * TILE_SIZE + 2, l1.c_str(), (int)l1.length());
            TextOutA(hdc, x * TILE_SIZE + 4, y * TILE_SIZE + 18, l2.c_str(), (int)l2.length());
        } else if (len >= 4) {
            std::string s(text);
            std::string l1 = s.substr(0, 2);
            std::string l2 = s.substr(2);
            TextOutA(hdc, x * TILE_SIZE + 8, y * TILE_SIZE + 2, l1.c_str(), (int)l1.length());
            TextOutA(hdc, x * TILE_SIZE + 8, y * TILE_SIZE + 18, l2.c_str(), (int)l2.length());
        } else {
            TextOutA(hdc, x * TILE_SIZE + 8, y * TILE_SIZE + 10, text, (int)len);
        }
    }
}

void GetDrawParams(int element, COLORREF& bg, COLORREF& txt, const char*& t, bool& transparent) {
    const ElementDef& def = GetElementDef(element);

    if (def.type == TYPE_OBJECT) {
        bg = def.color;
        txt = RGB(0,0,0);
        t = nullptr;
        transparent = false;
    } else if (def.type != TYPE_NONE) {
        // Text
        t = def.displayText.c_str();
        if (def.textHasBg) {
            bg = def.color;
            txt = RGB(0,0,0);
            transparent = false;
        } else {
            bg = RGB(0,0,0);
            txt = def.color;
            transparent = true;
        }
    }
}

void PaintGame(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);

    const LevelDef* board = nullptr;
    if (!isEditorMode && currentLevelIndex >= 0 && currentLevelIndex < levels.size()) {
        const auto& level = levels[currentLevelIndex];
        if (level.width == currentWidth && level.height == currentHeight) board = &level;
    }
    auto color = [&](int element, bool active = false) {
        if (board) {
            auto it = board->colors.find(element);
            if (it != board->colors.end()) return active ? it->second.active : it->second.normal;
        }
        return element == EMPTY ? C_BG : GetElementDef(element).color;
    };
    std::vector<bool> activeWords;
    if (board && !board->colors.empty()) {
        activeWords.resize(currentState.grid.size());
        VisitRules(currentState, [&](int, int, int x, int y, int, int, int endX, int endY) {
            int step = x == endX ? currentWidth : 1;
            for (int i = y*currentWidth+x; i <= endY*currentWidth+endX; i += step)
                activeWords[i] = true;
        });
    }
    HBRUSH bg = CreateSolidBrush(color(EMPTY));
    RECT rc; GetClientRect(hwnd, &rc);
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);

    // Paint inert scenery first so it never obscures players or words.
    if (board) {
        for (auto [cell, element] : board->scenery)
            DrawRect(hdc, cell % currentWidth, cell / currentWidth, color(element), nullptr, 0, false);
    }

    // Draw Grid
    for (int y = 0; y < currentHeight; y++) {
        for (int x = 0; x < currentWidth; x++) {
            if (GetCell(currentState, x, y).objects.empty()) continue;
            for (auto& obj : GetCell(currentState, x, y).objects) {
                COLORREF bg = RGB(0,0,0);
                COLORREF txt = RGB(0,0,0);
                const char* t = nullptr;
                bool transparent = false;
                GetDrawParams(obj.element, bg, txt, t, transparent);
                if (!activeWords.empty()) {
                    auto shade = color(obj.element, activeWords[y*currentWidth+x]);
                    if (transparent) txt = shade;
                    else bg = shade;
                }
                DrawRect(hdc, x, y, bg, t, txt, transparent);
            }
        }
    }

    if (showGrid) {
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(80, 80, 80));
        HGDIOBJ old = SelectObject(hdc, pen);
        for(int x=0; x<=currentWidth; x++) {
            MoveToEx(hdc, x*TILE_SIZE, 0, NULL);
            LineTo(hdc, x*TILE_SIZE, currentHeight*TILE_SIZE);
        }
        for(int y=0; y<=currentHeight; y++) {
            MoveToEx(hdc, 0, y*TILE_SIZE, NULL);
            LineTo(hdc, currentWidth*TILE_SIZE, y*TILE_SIZE);
        }
        SelectObject(hdc, old);
        DeleteObject(pen);
    }

    if (currentState.hasWon) {
         SetBkMode(hdc, TRANSPARENT);
         SetTextColor(hdc, RGB(0, 255, 0));
         TextOutA(hdc, 10, 10, "WIN! NEXT LEVEL...", 18);
    }

    if (isEditorMode) {
        // Draw Editor UI Overlay
        SetBkMode(hdc, OPAQUE);
        SetBkColor(hdc, RGB(50, 50, 50));
        SetTextColor(hdc, RGB(255, 255, 255));
        TextOutA(hdc, 10, 10, " EDITOR MODE ", 13);

        char buf[64];
        int elem = editorPalette[editorPaletteIdx];
        std::string name = GetElementName(elem);
        sprintf_s(buf, "Selected: %s", name.c_str());
        TextOutA(hdc, 10, 30, buf, (int)strlen(buf));
    }

    if (solverRunning.load()) {
        RECT statusRect = {10, 10, rc.right - 10, 58};
        HBRUSH statusBrush = CreateSolidBrush(RGB(30, 30, 30));
        FillRect(hdc, &statusRect, statusBrush);
        DeleteObject(statusBrush);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 220, 80));
        const char* status = cancelSolver.load() ? "CANCELLING..." :
            (liveSolverPreview.load() ? "SOLVING...  (Esc cancels, V hides preview)" :
                                        "SOLVING...  (Esc cancels, V shows preview)");
        TextOutA(hdc, 20, 15, status, (int)strlen(status));
        RECT detailRect = {20, 33, rc.right - 20, 54};
        DrawTextA(hdc, solverProgressText.c_str(), -1, &detailRect,
                  DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    } else if (solutionPlaying) {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 220, 80));
        TextOutA(hdc, 150, currentHeight * TILE_SIZE + 13,
                 "Esc stops playback", 18);
    }

    EndPaint(hwnd, &ps);
}
