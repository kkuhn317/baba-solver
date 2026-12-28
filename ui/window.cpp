#include "window.h"
#include "playback.h"
#include "../levels.h"
#include <cstdio>

HWND hPaletteWnd = NULL;
HWND hSolutionButton = NULL;
bool showGrid = false;
int lastEditX = -1;
int lastEditY = -1;

void RestoreGameWindowTitle(HWND hwnd) {
    if (currentLevelIndex >= 0 && currentLevelIndex < levels.size() && !levels[currentLevelIndex].title.empty()) {
        SetWindowTextA(hwnd, ("Native Baba - " + levels[currentLevelIndex].title + "  |  F2 Campaign").c_str());
        return;
    }
    char title[64];
    sprintf_s(title, "Native Baba - Level %d  |  F2 Campaign", currentLevelIndex + 1);
    SetWindowTextA(hwnd, title);
}

// --- WINDOWS MAIN ---
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_SIZE:
        if (hSolutionButton) {
            MoveWindow(hSolutionButton, 10, currentHeight * TILE_SIZE + 6, 125, 30, TRUE);
        }
        return 0;
    case WM_PAINT:
        PaintGame(hwnd);
        return 0;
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
        if (wParam == VK_F2 && !isEditorMode) {
            if (!(lParam & (1L << 30))) ShowCampaign(hwnd);
            return 0;
        }
        if(wParam == VK_LEFT) dx=-1;
        if(wParam == VK_RIGHT) dx=1;
        if(wParam == VK_UP) dy=-1;
        if(wParam == VK_DOWN) dy=1;
        if(wParam >= '0' && wParam <= '9') {
            int level = (wParam == '0') ? 9 : (wParam - '1');
            if (level < levels.size()) {
                ClearSolution();
                LoadLevel(level, hwnd);
                RestoreGameWindowTitle(hwnd);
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
                RestoreGameWindowTitle(hwnd);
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

            SetWindowTextA(hwnd, isEditorMode ? "Native Baba - EDITOR MODE  |  F3 Objects and words" : "Native Baba");
            ShowWindow(hPaletteWnd, isEditorMode ? SW_SHOW : SW_HIDE);
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        }
        if(isEditorMode) {
            if (wParam == VK_F3) {
                if (!(lParam & (1L << 30))) ChooseEditorNoun(hwnd);
                return 0;
            }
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
                if (SaveLevelToFile("level.txt"))
                    MessageBoxA(hwnd, "Level saved to level.txt", "Editor", MB_OK);
                else MessageBoxA(hwnd, "Could not save. Check file access and the number of distinct tiles.", "Editor", MB_ICONERROR);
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
            RestoreGameWindowTitle(hwnd);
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
            AdvancePlayback(hwnd);
            return 0;
        }
        break;
    case WM_SOLVER_PREVIEW:
        UpdateSolverPreview(hwnd, static_cast<unsigned int>(wParam));
        return 0;
    case WM_SOLVER_COMPLETE:
        CompleteSolverJob(hwnd, *reinterpret_cast<const SolverResult*>(lParam));
        return 0;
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
