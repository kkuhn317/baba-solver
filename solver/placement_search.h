#pragma once
#include "../solver.h"
#include <tuple>
#include <set>

bool MatchesCollision(const SinkEvent& wanted, const std::vector<SinkEvent>& events);
std::string SolveExactPlacements(
    const GameState& startState,
    const std::vector<std::tuple<int, int, int>>& placements,
    const std::function<bool(const GameState&)>& goal,
    const SinkEvent* collision,
    int maxIterations,
    const std::atomic<bool>* cancel,
    const SolverProgressCallback& progress,
    const std::string& attemptName, const std::set<int>& reserved = {});
