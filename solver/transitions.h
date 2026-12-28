#pragma once
#include "../solver.h"

std::string CleanSolution(const GameState& start, const std::string& moves,
                          const std::atomic<bool>* cancel = nullptr);

struct ConcreteTransition {
    bool found = false;
    GameState state;
    std::string moves;
};

std::string GetLogicHash(const GameState& s);
ConcreteTransition FindConcreteTransition(
    const GameState& start,
    const std::function<bool(const GameState&)>& isGoal,
    int maxDepth,
    int maxStates,
    const std::function<bool(const GameState&, const GameState&)>& allowTransition = {},
    const std::atomic<bool>* cancel = nullptr,
    const SolverProgressCallback& progress = {},
    const std::string& progressTarget = "Logic transition");
bool ReplayConcreteMoves(const GameState& start, const std::string& moves, GameState& result,
                                const CollisionEvent* collision = nullptr);
ConcreteTransition WalkToWin(const GameState& state, const std::atomic<bool>* cancel,
                                    const SolverProgressCallback& progress);
