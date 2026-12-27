#pragma once
#include "solver_controller.h"

extern GameState solutionStartState;
extern std::string solutionMoves;
extern bool solutionPlaying;
extern int solutionStartWidth, solutionStartHeight, solutionStartLevelIndex;

void ClearSolution();
std::string ExtractSolutionMoves(SolverKind kind, const std::string& result);
void StartSolutionPlayback(HWND hwnd);
void StopSolutionPlayback(HWND hwnd);
void AdvancePlayback(HWND hwnd);
