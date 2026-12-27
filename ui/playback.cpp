#include "window.h"
#include "playback.h"

GameState solutionStartState;
std::string solutionMoves;
size_t solutionMoveIndex = 0;
bool solutionPlaying = false;
int solutionStartWidth = 0;
int solutionStartHeight = 0;
int solutionStartLevelIndex = 0;

void ClearSolution() {
    solutionMoves.clear();
    solutionStartState = {};
    EnableWindow(hSolutionButton, FALSE);
}

std::string ExtractSolutionMoves(SolverKind kind, const std::string& result) {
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

void StopSolutionPlayback(HWND hwnd) {
    if (!solutionPlaying) return;
    KillTimer(hwnd, SOLUTION_TIMER_ID);
    solutionPlaying = false;
    EnableWindow(hSolutionButton, !solutionMoves.empty());
    if (GetActiveWindow() == hwnd) SetFocus(hwnd);
    RestoreGameWindowTitle(hwnd);
    InvalidateRect(hwnd, NULL, TRUE);
}

void StartSolutionPlayback(HWND hwnd) {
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

void AdvancePlayback(HWND hwnd) {
    if (solutionMoveIndex >= solutionMoves.size()) {
        StopSolutionPlayback(hwnd);
        return;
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
}
