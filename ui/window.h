#pragma once
#include "../game.h"

extern HWND hPaletteWnd;
extern HWND hSolutionButton;
extern bool showGrid;
constexpr UINT_PTR SOLUTION_TIMER_ID = 1;
constexpr int ID_VIEW_SOLUTION = 1001;

void RestoreGameWindowTitle(HWND hwnd);
void ShowCampaign(HWND hwnd);
LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
LRESULT CALLBACK PaletteProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
void ExportLevel();
bool SaveLevelToFile(const char* filename);
void ChooseEditorNoun(HWND hwnd);
void LoadLevelFromFile(const char* filename, HWND hwnd);
void PaintGame(HWND hwnd);
void DrawRect(HDC hdc, int x, int y, COLORREF bg, const char* text, COLORREF color, bool transparent);
void GetDrawParams(int element, COLORREF& bg, COLORREF& color, const char*& text, bool& transparent);
