#include <windows.h>
#include <vector>
#include <string>
#include <map>
#include <algorithm>
#include <set>
#include <queue>
#include <unordered_set>
#include <tuple>
#include <utility>
#include <iostream>
#include <fstream>
#include <atomic>
#include <memory>
#include <thread>
#include <mutex>
#include <chrono>
#include <sstream>
#include "constants.h"
#include "definitions.h"
#include "game.h"
#include "movement.h"
#include "solver.h"
#include "levels.h"

HWND hPaletteWnd = NULL;
HWND hSolutionButton = NULL;
bool showGrid = false;
int lastEditX = -1;
int lastEditY = -1;

constexpr UINT WM_SOLVER_COMPLETE = WM_APP + 1;
constexpr UINT WM_SOLVER_PREVIEW = WM_APP + 2;
constexpr UINT_PTR SOLUTION_TIMER_ID = 1;
constexpr int ID_VIEW_SOLUTION = 1001;

enum class SolverKind {
    Basic,
    Optimized,
    Logic
};

struct SolverResult {
    SolverKind kind;
    std::string text;
    GameState startState;
    int startWidth;
    int startHeight;
    int startLevelIndex;
};

std::atomic<bool> solverRunning{false};
std::atomic<bool> cancelSolver{false};
std::atomic<bool> appClosing{false};
std::atomic<bool> liveSolverPreview{true};
std::atomic<unsigned int> solverGeneration{0};
std::shared_ptr<LogicSolver> activeLogicSolver;
std::mutex solverPreviewMutex;
GameState solverPreviewState;
GameState solverViewStartState;
std::string solverPreviewStatus;
std::string solverProgressText;
unsigned int solverPreviewGeneration = 0;
GameState solutionStartState;
std::string solutionMoves;
size_t solutionMoveIndex = 0;
bool solutionPlaying = false;
int solutionStartWidth = 0;
int solutionStartHeight = 0;
int solutionStartLevelIndex = 0;

void DrawRect(HDC hdc, int x, int y, COLORREF bgColor, const char* text = nullptr, COLORREF textColor = RGB(0,0,0), bool transparent = false) {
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
        if (len == 6) {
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

static void RestoreGameWindowTitle(HWND hwnd) {
    char title[64];
    sprintf_s(title, "Native Baba - Level %d", currentLevelIndex + 1);
    SetWindowTextA(hwnd, title);
}

static void ClearSolution() {
    solutionMoves.clear();
    solutionStartState = {};
    EnableWindow(hSolutionButton, FALSE);
}

static void StartSolverJob(HWND hwnd, SolverKind kind,
                           std::shared_ptr<LogicSolver> continuingLogic = nullptr) {
    bool expected = false;
    if (!solverRunning.compare_exchange_strong(expected, true)) return;
    if (!continuingLogic) ClearSolution();
    cancelSolver.store(false);
    unsigned int generation = solverGeneration.fetch_add(1) + 1;

    GameState snapshot = currentState;
    solverViewStartState = snapshot;
    int snapshotWidth = currentWidth;
    int snapshotHeight = currentHeight;
    int snapshotLevelIndex = currentLevelIndex;
    std::shared_ptr<LogicSolver> logic = continuingLogic;
    if (kind == SolverKind::Logic && !logic) {
        logic = std::make_shared<LogicSolver>(snapshot);
        activeLogicSolver = logic;
    }

    SetWindowTextA(hwnd, "Native Baba - SOLVING...");
    solverProgressText = "Preparing search...";
    EnableWindow(hSolutionButton, FALSE);
    InvalidateRect(hwnd, NULL, TRUE);

    std::thread([hwnd, kind, snapshot = std::move(snapshot), snapshotWidth,
                 snapshotHeight, snapshotLevelIndex, logic = std::move(logic), generation]() mutable {
        SolverResult result{kind, "", snapshot, snapshotWidth, snapshotHeight, snapshotLevelIndex};
        auto lastPreview = std::chrono::steady_clock::now() - std::chrono::seconds(1);
        auto publishProgress = [hwnd, generation, &lastPreview](
                                   const GameState& state, const SolverProgress& progress) {
            auto now = std::chrono::steady_clock::now();
            if (now - lastPreview < std::chrono::milliseconds(150)) return;
            lastPreview = now;

            std::ostringstream status;
            status << progress.target;
            if (!progress.phase.empty()) status << " | " << progress.phase;
            if (progress.depthOrPushes >= 0) status << " | Step " << progress.depthOrPushes;
            status << " | Checked " << progress.processed
                   << " | Queue " << progress.queued;
            if (progress.heuristic >= 0) status << " | Estimate " << progress.heuristic;
            std::string statusText = status.str();
            size_t textPrefix = 0;
            while ((textPrefix = statusText.find("TEXT_", textPrefix)) != std::string::npos) {
                statusText.erase(textPrefix, 5);
            }

            {
                std::lock_guard<std::mutex> lock(solverPreviewMutex);
                if (liveSolverPreview.load()) solverPreviewState = state;
                solverPreviewStatus = std::move(statusText);
                solverPreviewGeneration = generation;
            }
            if (!appClosing.load() && IsWindow(hwnd)) {
                PostMessage(hwnd, WM_SOLVER_PREVIEW, generation, 0);
            }
        };
        try {
            if (kind == SolverKind::Basic) result.text = Solve(snapshot, &cancelSolver, publishProgress);
            else if (kind == SolverKind::Optimized) {
                result.text = SolveOptimized(snapshot, -1, -1, 200000, &cancelSolver, publishProgress);
            } else {
                result.text = logic->NextSolution(&cancelSolver, publishProgress);
            }
        } catch (const std::exception& error) {
            result.text = std::string("Solver error: ") + error.what();
        } catch (...) {
            result.text = "Solver error: unknown exception";
        }

        // SendMessage keeps the stack-backed result alive until the UI thread
        // has copied/displayed it, avoiding detached-thread ownership leaks.
        if (!appClosing.load() && IsWindow(hwnd)) {
            SendMessage(hwnd, WM_SOLVER_COMPLETE, 0, reinterpret_cast<LPARAM>(&result));
        }
    }).detach();
}

static std::string ExtractSolutionMoves(SolverKind kind, const std::string& result) {
    std::string moves;
    if (kind == SolverKind::Logic) {
        const std::string marker = "MOVES: ";
        size_t start = result.rfind(marker);
        if (start == std::string::npos) return "";
        start += marker.size();
        size_t end = result.find('\n', start);
        moves = result.substr(start, end == std::string::npos ? end : end - start);
    } else {
        moves = result;
    }

    if (moves.empty()) return "";
    for (char move : moves) {
        if (move != 'L' && move != 'R' && move != 'U' && move != 'D') return "";
    }
    return moves;
}

static void StopSolutionPlayback(HWND hwnd) {
    if (!solutionPlaying) return;
    KillTimer(hwnd, SOLUTION_TIMER_ID);
    solutionPlaying = false;
    EnableWindow(hSolutionButton, !solutionMoves.empty());
    if (GetActiveWindow() == hwnd) SetFocus(hwnd);
    RestoreGameWindowTitle(hwnd);
    InvalidateRect(hwnd, NULL, TRUE);
}

static void StartSolutionPlayback(HWND hwnd) {
    if (solverRunning.load() || solutionPlaying || solutionMoves.empty()) return;
    // A mouse click focuses the button. Disabling it while focused can
    // leave keyboard input with no recipient for the rest of the game.
    SetFocus(hwnd);
    if (!SetTimer(hwnd, SOLUTION_TIMER_ID, 250, NULL)) {
        MessageBoxA(hwnd, "Could not start the playback timer.", "View Solution", MB_OK | MB_ICONERROR);
        return;
    }
    solutionPlaying = true;
    solutionMoveIndex = 0;
    currentWidth = solutionStartWidth;
    currentHeight = solutionStartHeight;
    currentLevelIndex = solutionStartLevelIndex;
    currentState = solutionStartState;
    ParseRules(currentState);
    CheckWin(currentState);
    undoStack.clear();
    EnableWindow(hSolutionButton, FALSE);
    SetWindowTextA(hwnd, "Native Baba - PLAYING SOLUTION...");
    SetWindowPos(hwnd, NULL, 0, 0,
                 currentWidth * TILE_SIZE + 20,
                 currentHeight * TILE_SIZE + 40 + CONTROL_BAR_HEIGHT,
                 SWP_NOMOVE | SWP_NOZORDER);
    InvalidateRect(hwnd, NULL, TRUE);
}

// --- WINDOWS MAIN ---
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_SIZE:
        if (hSolutionButton) {
            MoveWindow(hSolutionButton, 10, currentHeight * TILE_SIZE + 6, 125, 30, TRUE);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        
        // Draw BG
        HBRUSH bg = CreateSolidBrush(C_BG);
        RECT rc; GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);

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
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN: {
        if (solverRunning.load() || solutionPlaying) return 0;
        if (isEditorMode) {
            int x = LOWORD(lParam) / TILE_SIZE;
            int y = HIWORD(lParam) / TILE_SIZE;
            if (x >= 0 && x < currentWidth && y >= 0 && y < currentHeight) {
                lastEditX = x;
                lastEditY = y;
                Cell& c = GetCell(currentState, x, y);
                if (uMsg == WM_LBUTTONDOWN) {
                    c.objects.clear();
                    c.objects.push_back({editorPalette[editorPaletteIdx]});
                } else {
                    if (!c.objects.empty()) c.objects.pop_back();
                }
                ParseRules(currentState); // Update rules immediately
                InvalidateRect(hwnd, NULL, TRUE);
            }
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (solverRunning.load() || solutionPlaying) return 0;
        if (isEditorMode && (wParam & (MK_LBUTTON | MK_RBUTTON))) {
            int x = LOWORD(lParam) / TILE_SIZE;
            int y = HIWORD(lParam) / TILE_SIZE;
            if (x >= 0 && x < currentWidth && y >= 0 && y < currentHeight) {
                if (x != lastEditX || y != lastEditY) {
                    lastEditX = x;
                    lastEditY = y;
                    Cell& c = GetCell(currentState, x, y);
                    if (wParam & MK_LBUTTON) {
                        c.objects.clear();
                        c.objects.push_back({editorPalette[editorPaletteIdx]});
                    }
                    else if (!c.objects.empty()) c.objects.pop_back();
                    
                    ParseRules(currentState);
                    InvalidateRect(hwnd, NULL, TRUE);
                }
            }
        }
        return 0;
    }
    case WM_KEYDOWN: {
        // Keep the snapshot being searched immutable. System/window messages
        // still flow normally, so Windows continues to regard the app as responsive.
        if (solverRunning.load()) {
            if (wParam == VK_ESCAPE) {
                cancelSolver.store(true);
                SetWindowTextA(hwnd, "Native Baba - CANCELLING...");
                InvalidateRect(hwnd, NULL, TRUE);
            } else if (wParam == 'V') {
                bool enabled = !liveSolverPreview.load();
                liveSolverPreview.store(enabled);
                if (!enabled) currentState = solverViewStartState;
                InvalidateRect(hwnd, NULL, TRUE);
            }
            return 0;
        }
        if (solutionPlaying) {
            if (wParam == VK_ESCAPE) StopSolutionPlayback(hwnd);
            return 0;
        }
        int dx=0, dy=0;
        if(wParam == VK_LEFT) dx=-1;
        if(wParam == VK_RIGHT) dx=1;
        if(wParam == VK_UP) dy=-1;
        if(wParam == VK_DOWN) dy=1;
        if(wParam >= '0' && wParam <= '9') {
            int level = (wParam == '0') ? 9 : (wParam - '1');
            if (level < levels.size()) {
                ClearSolution();
                LoadLevel(level, hwnd);
                InvalidateRect(hwnd, NULL, TRUE);
            }
            return 0;
        }
        if(wParam == VK_NEXT || wParam == VK_PRIOR) {
            if (!levels.empty()) {
                int delta = (wParam == VK_NEXT) ? 1 : -1;
                int nextLevel = (currentLevelIndex + delta + (int)levels.size()) % (int)levels.size();
                ClearSolution();
                LoadLevel(nextLevel, hwnd);
                InvalidateRect(hwnd, NULL, TRUE);
            }
            return 0;
        }
        if(wParam == 'Z') {
            if (!undoStack.empty()) {
                currentState = undoStack.back();
                undoStack.pop_back();
                ParseRules(currentState);
                CheckWin(currentState);
                InvalidateRect(hwnd, NULL, TRUE);
            }
            return 0;
        }
        if(wParam == 'G') {
            showGrid = !showGrid;
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        }
        
        // Editor Toggles
        if(wParam == 'E') {
            isEditorMode = !isEditorMode;
            ClearSolution();
            
            if (isEditorMode) {
                // Entering Editor: Reset to starting position
                currentState = initialLevelState;
                currentWidth = initialWidth;
                currentHeight = initialHeight;
                undoStack.clear();
                ParseRules(currentState);
                
                // Resize window to match initial state
                int newWidth = currentWidth * TILE_SIZE + 20;
                int newHeight = currentHeight * TILE_SIZE + 40 + CONTROL_BAR_HEIGHT;
                SetWindowPos(hwnd, NULL, 0, 0, newWidth, newHeight, SWP_NOMOVE | SWP_NOZORDER);
            } else {
                // Exiting Editor: Save current state as the new "Reset" point
                initialLevelState = currentState;
                initialWidth = currentWidth;
                initialHeight = currentHeight;
                undoStack.clear();
            }

            SetWindowTextA(hwnd, isEditorMode ? "Native Baba - EDITOR MODE" : "Native Baba");
            ShowWindow(hPaletteWnd, isEditorMode ? SW_SHOW : SW_HIDE);
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        }
        if(isEditorMode) {
            if (GetKeyState(VK_CONTROL) & 0x8000) {
                bool resized = false;
                if (wParam == VK_RIGHT) { ResizeGrid(currentWidth + 1, currentHeight); resized = true; }
                else if (wParam == VK_LEFT) { ResizeGrid(currentWidth - 1, currentHeight); resized = true; }
                else if (wParam == VK_DOWN) { ResizeGrid(currentWidth, currentHeight + 1); resized = true; }
                else if (wParam == VK_UP) { ResizeGrid(currentWidth, currentHeight - 1); resized = true; }

                if (resized) {
                    int newWidth = currentWidth * TILE_SIZE + 20;
                    int newHeight = currentHeight * TILE_SIZE + 40 + CONTROL_BAR_HEIGHT;
                    SetWindowPos(hwnd, NULL, 0, 0, newWidth, newHeight, SWP_NOMOVE | SWP_NOZORDER);
                    InvalidateRect(hwnd, NULL, TRUE);
                    return 0;
                }
            }

            if(wParam == 'W') {
                editorPaletteIdx = (editorPaletteIdx + 1) % editorPalette.size();
                InvalidateRect(hwnd, NULL, TRUE);
                if(hPaletteWnd) InvalidateRect(hPaletteWnd, NULL, TRUE);
            }
            if(wParam == 'Q') {
                editorPaletteIdx = (editorPaletteIdx - 1 + editorPalette.size()) % editorPalette.size();
                InvalidateRect(hwnd, NULL, TRUE);
                if(hPaletteWnd) InvalidateRect(hPaletteWnd, NULL, TRUE);
            }
            if(wParam == 'S') {
                SaveLevelToFile("level.txt");
                MessageBoxA(hwnd, "Level saved to level.txt", "Editor", MB_OK);
            }
            if(wParam == 'L') {
                LoadLevelFromFile("level.txt", hwnd);
                MessageBoxA(hwnd, "Level loaded from level.txt", "Editor", MB_OK);
                InvalidateRect(hwnd, NULL, TRUE);
            }
            if(wParam == 'X') {
                ExportLevel();
                MessageBoxA(NULL, "Level exported to console.", "Editor", MB_OK);
            }
            if(wParam == 'C') {
                if (MessageBoxA(hwnd, "Are you sure you want to clear the level?", "Clear Level", MB_YESNO | MB_ICONWARNING) == IDYES) {
                    currentState.grid.clear();
                    currentState.grid.resize(currentWidth * currentHeight);
                    currentState.hasWon = false;
                    undoStack.clear();
                    ParseRules(currentState);
                    InvalidateRect(hwnd, NULL, TRUE);
                }
            }
        } else {
            if(wParam == 'R') {
                // Reset to the state defined by the editor (or original level)
                currentState = initialLevelState;
                currentWidth = initialWidth;
                currentHeight = initialHeight;
                undoStack.clear();
                ParseRules(currentState);
                CheckWin(currentState);
                InvalidateRect(hwnd, NULL, TRUE);
                return 0;
            }
            if(wParam == 'S') {
                StartSolverJob(hwnd, SolverKind::Basic);
                return 0;
            }
            if(wParam == 'P') {
                StartSolverJob(hwnd, SolverKind::Optimized);
                return 0;
            }
            if(wParam == 'L') {
                StartSolverJob(hwnd, SolverKind::Logic);
                return 0;
            }
            
            if(dx!=0 || dy!=0) {
            if (currentState.hasWon) {
                // If previously won, pressing a key loads next level
                ClearSolution();
                LoadLevel(currentLevelIndex + 1, hwnd);
            } else {
                undoStack.push_back(currentState);
                currentState = MakeMove(currentState, dx, dy);
            }
            // Update Title
            char buf[64];
            sprintf_s(buf, "Native Baba - Level %d", currentLevelIndex + 1);
            SetWindowTextA(hwnd, buf);
            InvalidateRect(hwnd, NULL, TRUE);
            }
        }
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == ID_VIEW_SOLUTION && HIWORD(wParam) == BN_CLICKED) {
            StartSolutionPlayback(hwnd);
            return 0;
        }
        break;
    case WM_TIMER:
        if (wParam == SOLUTION_TIMER_ID && solutionPlaying) {
            if (solutionMoveIndex >= solutionMoves.size()) {
                StopSolutionPlayback(hwnd);
                return 0;
            }

            char move = solutionMoves[solutionMoveIndex++];
            int dx = 0, dy = 0;
            if (move == 'L') dx = -1;
            else if (move == 'R') dx = 1;
            else if (move == 'U') dy = -1;
            else if (move == 'D') dy = 1;
            currentState = MakeMove(currentState, dx, dy);
            InvalidateRect(hwnd, NULL, TRUE);

            if (solutionMoveIndex >= solutionMoves.size()) StopSolutionPlayback(hwnd);
            return 0;
        }
        break;
    case WM_SOLVER_PREVIEW: {
        unsigned int generation = static_cast<unsigned int>(wParam);
        if (!solverRunning.load() || generation != solverGeneration.load()) return 0;
        {
            std::lock_guard<std::mutex> lock(solverPreviewMutex);
            if (solverPreviewGeneration != generation) return 0;
            if (liveSolverPreview.load()) currentState = solverPreviewState;
            solverProgressText = solverPreviewStatus;
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_SOLVER_COMPLETE: {
        const SolverResult& result = *reinterpret_cast<const SolverResult*>(lParam);
        currentWidth = result.startWidth;
        currentHeight = result.startHeight;
        currentLevelIndex = result.startLevelIndex;
        currentState = result.startState;
        ParseRules(currentState);
        CheckWin(currentState);
        solverRunning.store(false);
        solverProgressText.clear();
        std::string moves = ExtractSolutionMoves(result.kind, result.text);
        if (!moves.empty()) {
            solutionStartState = result.startState;
            solutionStartWidth = result.startWidth;
            solutionStartHeight = result.startHeight;
            solutionStartLevelIndex = result.startLevelIndex;
            solutionMoves = std::move(moves);
        }
        EnableWindow(hSolutionButton, !solutionMoves.empty());
        RestoreGameWindowTitle(hwnd);
        InvalidateRect(hwnd, NULL, TRUE);

        if (result.kind == SolverKind::Logic) {
            bool terminal = result.text == "No Logic Solution" ||
                            result.text == "Logic Solver Timeout" ||
                            result.text == "Solver cancelled" ||
                            result.text.rfind("Solver error:", 0) == 0;
            if (terminal) {
                MessageBoxA(hwnd, result.text.c_str(), "Logic Solution", MB_OK);
                activeLogicSolver.reset();
            } else if (MessageBoxA(hwnd,
                       (result.text + "\n\nFind another solution?").c_str(),
                       "Logic Solution", MB_YESNO) == IDYES) {
                StartSolverJob(hwnd, SolverKind::Logic, activeLogicSolver);
            } else {
                activeLogicSolver.reset();
            }
        } else {
            const char* title = result.kind == SolverKind::Basic ? "Solution" : "Optimized Solution";
            MessageBoxA(hwnd, result.text.c_str(), title, MB_OK);
        }
        return 0;
    }
    case WM_DESTROY:
        appClosing.store(true);
        cancelSolver.store(true);
        KillTimer(hwnd, SOLUTION_TIMER_ID);
        DestroyWindow(hPaletteWnd);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR args, int nShow) {
    // 1. Create the console window
    AllocConsole();

    // Quick Edit puts the classic Windows console into a blocking selection
    // mode when it is clicked. A solver log write can then appear to freeze
    // until a key dismisses the selection, so disable that mode explicitly.
    HANDLE consoleInput = GetStdHandle(STD_INPUT_HANDLE);
    DWORD consoleMode = 0;
    if (consoleInput != INVALID_HANDLE_VALUE && GetConsoleMode(consoleInput, &consoleMode)) {
        consoleMode |= ENABLE_EXTENDED_FLAGS;
        consoleMode &= ~ENABLE_QUICK_EDIT_MODE;
        SetConsoleMode(consoleInput, consoleMode);
    }

    // 2. Connect std::cout and std::cerr to the new console window
    FILE* fp;
    freopen_s(&fp, "CONOUT$", "w", stdout);
    freopen_s(&fp, "CONOUT$", "w", stderr);
    std::cout.setf(std::ios::unitbuf);
    std::cerr.setf(std::ios::unitbuf);

    std::cout << "--- BABA SOLVER CONTROLS ---" << std::endl;
    std::cout << "ARROWS : Move" << std::endl;
    std::cout << "R      : Reset Level" << std::endl;
    std::cout << "Z      : Undo Move" << std::endl;
    std::cout << "G      : Toggle Grid" << std::endl;
    std::cout << "1-9, 0 : Load Level 1-10" << std::endl;
    std::cout << "PgUp/Dn: Cycle Levels" << std::endl;
    std::cout << "----------------------------" << std::endl;
    std::cout << "S      : Run Basic Solver (BFS)" << std::endl;
    std::cout << "P      : Run Push-Optimized Solver" << std::endl;
    std::cout << "L      : Run Logic Solver" << std::endl;
    std::cout << "----------------------------" << std::endl;
    std::cout << "E      : Toggle Editor Mode" << std::endl;
    std::cout << "Q/W    : Cycle Tile (or use Palette)" << std::endl;
    std::cout << "L-Click: Place Tile" << std::endl;
    std::cout << "R-Click: Remove Tile" << std::endl;
    std::cout << "S/L    : Save/Load Level (in Editor)" << std::endl;
    std::cout << "Ctrl+Arr : Resize Level (in Editor)" << std::endl;
    std::cout << "C      : Clear Level (in Editor)" << std::endl;
    std::cout << "----------------------------" << std::endl;

    WNDCLASS wc = { 0, WindowProc, 0, 0, hInst, 0, LoadCursor(0, IDC_ARROW), 0, 0, "BabaClass" };
    RegisterClass(&wc);
    
    InitLevels();
    
    int initialWidth = 20 * TILE_SIZE + 20;
    int initialHeight = 12 * TILE_SIZE + 40 + CONTROL_BAR_HEIGHT;
    HWND hwnd = CreateWindowEx(0, "BabaClass", "Native Baba", WS_OVERLAPPEDWINDOW, 100, 100, 
        initialWidth, initialHeight, 0, 0, hInst, 0);

    hSolutionButton = CreateWindowA("BUTTON", "View Solution",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        10, 12 * TILE_SIZE + 6, 125, 30,
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_VIEW_SOLUTION)), hInst, NULL);
    EnableWindow(hSolutionButton, FALSE);
    
    // Create Palette Window
    WNDCLASS wcPal = { 0, PaletteProc, 0, 0, hInst, 0, LoadCursor(0, IDC_ARROW), 0, 0, "BabaPalette" };
    RegisterClass(&wcPal);
    
    hPaletteWnd = CreateWindowEx(WS_EX_TOOLWINDOW, "BabaPalette", "Palette", WS_CAPTION | WS_SYSMENU, 
        100 + initialWidth + 10, 100, 180, 350, hwnd, 0, hInst, 0);

    LoadLevel(0, hwnd);
    ShowWindow(hwnd, nShow);
    MSG msg;
    while(GetMessage(&msg, 0, 0, 0)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return 0;
}
