#pragma once
#include "../solver.h"
#include <memory>

constexpr UINT WM_SOLVER_COMPLETE = WM_APP + 1;
constexpr UINT WM_SOLVER_PREVIEW = WM_APP + 2;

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

extern std::atomic<bool> solverRunning, cancelSolver, appClosing, liveSolverPreview;
extern GameState solverViewStartState;
extern std::string solverProgressText;

void StartSolverJob(HWND hwnd, SolverKind kind, std::shared_ptr<LogicSolver> continuingLogic = nullptr);
void UpdateSolverPreview(HWND hwnd, unsigned int generation);
void CompleteSolverJob(HWND hwnd, const SolverResult& result);
