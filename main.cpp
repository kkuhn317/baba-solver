#include "ui/window.h"
#include "levels.h"
#include <cstdio>
#include <iostream>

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
    std::cout << "F2     : Browse Baba Is You campaign" << std::endl;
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
    std::cout << "F3     : Choose any object or noun word (in Editor)" << std::endl;
    std::cout << "Ctrl+Arr : Resize Level (in Editor)" << std::endl;
    std::cout << "C      : Clear Level (in Editor)" << std::endl;
    std::cout << "----------------------------" << std::endl;

    WNDCLASS wc = { 0, WindowProc, 0, 0, hInst, 0, LoadCursor(0, IDC_ARROW), 0, 0, "BabaClass" };
    RegisterClass(&wc);

    InitLevels();

    int initialWidth = 20 * TILE_SIZE + 20;
    int initialHeight = 12 * TILE_SIZE + 40 + CONTROL_BAR_HEIGHT;
    HWND hwnd = CreateWindowEx(0, "BabaClass", "Native Baba  |  F2 Campaign", WS_OVERLAPPEDWINDOW, 100, 100,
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
        100 + initialWidth + 10, 100, 180, 40 + TILE_SIZE * int((editorPalette.size()+3)/4), hwnd, 0, hInst, 0);

    LoadLevel(0, hwnd);
    ShowWindow(hwnd, nShow);
    MSG msg;
    while(GetMessage(&msg, 0, 0, 0)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return 0;
}
