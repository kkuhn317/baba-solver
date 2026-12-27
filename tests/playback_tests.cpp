#include "../ui/window.h"
#include "../ui/playback.h"
#include "../levels.h"
#include <iostream>
#include <stdexcept>

static void Require(bool ok, const char* error) {
    if (!ok) throw std::runtime_error(error);
}

int main() {
    try {
        InitLevels();
        COLORREF bg{}, fg{};
        const char* label = nullptr;
        bool transparent = false;
        GetDrawParams(TEXT_GRASS, bg, fg, label, transparent);
        Require(label && std::string(label) == "GRASS", "missing grass word label");
        GetDrawParams(GRASS, bg, fg, label, transparent);
        Require(!label && !transparent, "grass object looks like a word");
        Require(levels.size() >= 2, "run from project directory");
        LoadLevel(0, nullptr);
        WNDCLASSA wc{};
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = "PlaybackTest";
        wc.lpfnWndProc = WindowProc;
        Require(RegisterClassA(&wc), "register window");
        HWND game = CreateWindowA(wc.lpszClassName, "", WS_OVERLAPPEDWINDOW,
            0, 0, 640, 640, nullptr, nullptr, wc.hInstance, nullptr);
        Require(game != nullptr, "create game window");
        hSolutionButton = CreateWindowA("BUTTON", "View Solution", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            0, 0, 100, 30, game, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_VIEW_SOLUTION)),
            wc.hInstance, nullptr);
        Require(hSolutionButton != nullptr, "create button");
        solutionStartState = currentState;
        solutionStartWidth = currentWidth;
        solutionStartHeight = currentHeight;
        solutionMoves = ExtractSolutionMoves(SolverKind::Logic, LogicSolver(currentState).NextSolution());
        Require(solutionMoves.size() > 1, "expected a multi-step solution");
        auto click = [&] {
            SetFocus(hSolutionButton);
            Require(GetFocus() == hSolutionButton, "button did not receive focus");
            SendMessage(hSolutionButton, BM_CLICK, 0, 0);
            Require(solutionPlaying && GetFocus() == game, "game lost focus on click");
        };
        auto key = [&](WPARAM code) {
            Require(GetFocus() == game, "game lost keyboard input");
            SendMessage(GetFocus(), WM_KEYDOWN, code, 0);
        };
        click();
        SendMessage(game, WM_TIMER, SOLUTION_TIMER_ID, 0);
        key(VK_ESCAPE);
        Require(!solutionPlaying && IsWindowEnabled(hSolutionButton), "Escape did not stop replay");
        click();
        for (size_t i = 0; i < solutionMoves.size(); ++i) SendMessage(game, WM_TIMER, SOLUTION_TIMER_ID, 0);
        Require(currentState.hasWon, "replay did not win");
        Require(!solutionPlaying && IsWindowEnabled(hSolutionButton), "replay did not finish");
        key('R');
        Require(SerializeState(currentState) == SerializeState(initialLevelState), "restart failed");
        key(VK_RIGHT);
        Require(SerializeState(currentState) != SerializeState(initialLevelState), "movement failed");
        key(VK_NEXT);
        Require(currentLevelIndex == 1 && !IsWindowEnabled(hSolutionButton), "level change failed");
        DestroyWindow(game);
        std::cout << "playback tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
