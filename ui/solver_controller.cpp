#include "window.h"
#include "playback.h"
#include <thread>
#include <sstream>
#include <mutex>
#include <chrono>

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

void StartSolverJob(HWND hwnd, SolverKind kind,
                           std::shared_ptr<LogicSolver> continuingLogic) {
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

void UpdateSolverPreview(HWND hwnd, unsigned int generation) {
    if (!solverRunning.load() || generation != solverGeneration.load()) return;
    {
        std::lock_guard<std::mutex> lock(solverPreviewMutex);
        if (solverPreviewGeneration != generation) return;
        if (liveSolverPreview.load()) currentState = solverPreviewState;
        solverProgressText = solverPreviewStatus;
    }
    InvalidateRect(hwnd, NULL, FALSE);
}

void CompleteSolverJob(HWND hwnd, const SolverResult& result) {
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
}
