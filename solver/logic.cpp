#include "expansion.h"
#include "transitions.h"
#include "pathfinding.h"
#include <iostream>

LogicSolver::LogicSolver(const GameState& startState) {
    GameState initial = startState;
    ParseRules(initial); // Ensure propertyMap is populated
    CheckWin(initial);
    startBoard = initial;
    q.push_back({initial, "", ""});
    visited.insert(GetLogicHash(initial));
}

std::vector<std::string> LogicSolver::ParsePlan(const std::string& plan) {
    std::vector<std::string> steps;
    std::string delim = "\n -> ";
    size_t start = 0;
    size_t end = plan.find(delim);

    // If plan starts with delim, skip the first empty part
    if (end == 0) {
        start = delim.length();
        end = plan.find(delim, start);
    }

    while (end != std::string::npos) {
        steps.push_back(plan.substr(start, end - start));
        start = end + delim.length();
        end = plan.find(delim, start);
    }
    if (start < plan.length()) {
        steps.push_back(plan.substr(start));
    }
    return steps;
}

bool LogicSolver::IsRedundant(const std::vector<std::string>& currentSteps) {
    for (const auto& oldSteps : foundPlans) {
        if (oldSteps.size() > currentSteps.size()) continue;

        size_t i = 0, j = 0;
        while (i < oldSteps.size() && j < currentSteps.size()) {
            if (oldSteps[i] == currentSteps[j]) i++;
            j++;
        }
        if (i == oldSteps.size()) return true;
    }
    return false;
}

std::string LogicSolver::Expansion::Run(int iterations) {
    players = FindAllPlayerPos(s);
    if (players.empty()) return {};
    Analyze();
    if (iterations == 1) {
        std::cout << "Initial Mutable Rules: " << currentlyActive.size() << std::endl;
        for(auto& r : currentlyActive) std::cout << " - " << GetSolverName(r.noun) << " IS " << GetSolverName(r.prop) << std::endl;
    }

    if (!current.resume && !current.triedUnlock) {
        current.triedUnlock = true;
        if (TryUnlock() || PrepareUnlock() || TrySinkHazard()) {
            solver.deferred.push_back(std::move(current));
            return {};
        }
        if (cancel && cancel->load()) return "Solver cancelled";
    }
    if (!current.resume && !current.triedCorridor) {
        current.triedCorridor = true;
        if (TryCorridor()) {
            solver.deferred.push_back(std::move(current));
            return {};
        }
        if (cancel && cancel->load()) return "Solver cancelled";
    }
    if (!current.resume && !current.triedPriorityCrosses) {
        current.triedPriorityCrosses = true;
        if (TryCrossRules(true)) return immediateSolution;
        if (enqueuedUsefulTransition) {
            solver.deferred.push_back(std::move(current));
            return {};
        }
    }
    if (current.preferBoardActions && !current.resume && TryBoardPush()) return immediateSolution;
    auto result = TryRuleChanges();
    if (!result.empty() || enqueuedUsefulTransition) return result;
    if (TryCrossRules(false)) return immediateSolution;
    result = TrySwaps();
    if (!result.empty()) return result;
    result = NeutralizeHazards();
    if (!result.empty()) return result;
    ClearBlockages();
    return {};
}

std::string LogicSolver::NextSolution(const std::atomic<bool>* cancel,
                                      const SolverProgressCallback& progress) {
    auto result = Search(cancel, progress);
    const std::string marker = "MOVES: ";
    auto offset = result.rfind(marker);
    if (offset == std::string::npos) return result;
    offset += marker.size();
    auto moves = result.substr(offset);
    auto cleaned = CleanSolution(startBoard, moves, cancel);
    if (cancel && cancel->load()) return "Solver cancelled";
    if (cleaned.size() < moves.size()) {
        std::cout << "  [Cleanup] " << moves.size() << " -> " << cleaned.size() << " moves\n";
        result.replace(offset, moves.size(), cleaned);
    }
    return result;
}

std::string LogicSolver::Search(const std::atomic<bool>* cancel,
                                const SolverProgressCallback& progress) {
    int iterations = 0;
    std::cout << "--- Starting Logic Solver ---" << std::endl;

    while(!q.empty() || !deferred.empty()) {
        if (q.empty()) q.swap(deferred);
        if (cancel && cancel->load()) return "Solver cancelled";
        iterations++;
        if (iterations > 5000) {
            std::cout << "Logic Solver Timeout reached." << std::endl;
            return "Logic Solver Timeout";
        }

        auto current = std::move(q.front()); q.pop_front();
        GameState& s = current.state;

        if (progress) {
            progress(s, {"Logic plan", current.resume ? "resuming alternatives" : "planning rules", -1,
                         static_cast<size_t>(iterations), q.size(), visited.size(), -1});
            if (cancel && cancel->load()) return "Solver cancelled";
        }

        if (iterations % 100 == 0 || iterations == 1) {
            std::cout << "Logic Iteration " << iterations << " | Queue: " << q.size() << " | Plan Length: " << current.plan.length() << std::endl;
        }

        ConcreteTransition walkToWin;
        if (!current.resume || s.hasWon) walkToWin = WalkToWin(s, cancel, progress);
        if (walkToWin.found) {
            std::string sol = current.plan + "\n -> Reach WIN\nMOVES: " + current.moves + walkToWin.moves;
            std::vector<std::string> steps = ParsePlan(current.plan + "\n -> Reach WIN");
            if (!IsRedundant(steps)) {
                foundPlans.push_back(steps);
                return sol;
            }
            continue;
        }

        Expansion expansion{*this, current, s, cancel, progress};
        auto result = expansion.Run(iterations);
        if (!result.empty()) return result;
    }
    return "No Logic Solution";
}
