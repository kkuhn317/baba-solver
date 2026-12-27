#include "expansion.h"
#include "transitions.h"
#include "pathfinding.h"
#include "placement_search.h"
#include "heuristics.h"
#include <algorithm>
#include <iostream>

bool LogicSolver::Expansion::TryPushState(
    const std::vector<Rule>& newMutableRules, const std::string& stepDesc,
    const std::vector<std::tuple<int, int, int>>& placements,
    const std::string& lastBrokenRule) {
    if (cancel && cancel->load()) return false;
    std::string currentAttempt = stepDesc;
    const std::string stepPrefix = "\n -> ";
    if (currentAttempt.rfind(stepPrefix, 0) == 0) {
        currentAttempt.erase(0, stepPrefix.size());
    }
    currentAttempt = "Trying: " + currentAttempt;
    if (progress) {
        progress(s, {currentAttempt, "planning legal moves", -1,
                     0, 0, solver.visited.size(), -1});
    }
    auto goal = [&](const GameState& candidate) {
        for (const auto& placement : placements) {
            auto [element, x, y] = placement;
            bool present = false;
            const Cell& cell = GetCell(candidate, x, y);
            for (const auto& object : cell.objects) {
                if (object.element == element) { present = true; break; }
            }
            if (!present) return false;
        }

        // A transition only promises the rules it is adding and
        // the rules it is removing. Unrelated active rules may be
        // displaced along the way; preserving them needlessly
        // rejects valid Baba Is You solutions.
        for (const auto& rule : newMutableRules) {
            bool wasActive = false;
            for (const auto& oldRule : currentlyActive) {
                if (oldRule.noun == rule.noun && oldRule.prop == rule.prop) {
                    wasActive = true;
                    break;
                }
            }
            if (!wasActive && !IsRuleActive(candidate, rule)) return false;
        }
        for (const auto& oldRule : currentlyActive) {
            bool retained = false;
            for (const auto& newRule : newMutableRules) {
                if (oldRule.noun == newRule.noun && oldRule.prop == newRule.prop) {
                    retained = true;
                    break;
                }
            }
            if (!retained && IsRuleActive(candidate, oldRule)) return false;
        }

        return !FindAllPlayerPos(candidate).empty();
    };

    ConcreteTransition transition;
    bool preferredRuleTransition = false;

    // For an unconstrained property-rule goal, use the push-level
    // solver rather than guessing a physical three-cell location.
    // Replay its path from the real state before accepting it.
    if (placements.empty()) {
        for (const auto& newRule : newMutableRules) {
            bool wasActive = false;
            for (const auto& oldRule : currentlyActive) {
                if (oldRule.noun == newRule.noun && oldRule.prop == newRule.prop) {
                    wasActive = true;
                    break;
                }
            }
            if (!wasActive && IsProperty(newRule.prop)) {
                std::cout << "  [Logic] Searching for " << GetSolverName(newRule.noun)
                          << " IS " << GetSolverName(newRule.prop) << std::endl;
                std::string moves = SolveOptimized(s, newRule.noun, newRule.prop, 300000,
                                                   cancel, progress);
                GameState replayed;
                if (!moves.empty() && ReplayConcreteMoves(s, moves, replayed) && goal(replayed)) {
                    RuleSearchContext completedContext =
                        BuildRuleSearchContext(s, newRule.noun, newRule.prop);
                    preferredRuleTransition =
                        HasPreferredRuleLayout(replayed, completedContext);
                    transition = {true, std::move(replayed), std::move(moves)};
                    break;
                }
            }
        }
    } else {
        std::string moves = SolveExactPlacements(
            s, placements, goal, nullptr, 5000, cancel, progress, currentAttempt);
        GameState replayed;
        if (!moves.empty() && moves != "Solver cancelled" &&
            ReplayConcreteMoves(s, moves, replayed) && goal(replayed)) {
            transition = {true, std::move(replayed), std::move(moves)};
        }
    }

    if (!transition.found && placements.empty()) {
        int maxDepth = (std::min)(40, 16 + static_cast<int>(placements.size()) * 6);
        transition = FindConcreteTransition(s, goal, maxDepth, 50000, {}, cancel,
                                            progress, currentAttempt);
    }
    if (!transition.found || transition.moves.empty()) return false;
    if (!solver.visited.insert(GetLogicHash(transition.state)).second) return false;

    ConcreteTransition finish = WalkToWin(transition.state, cancel, progress);
    if (finish.found) {
        immediateSolution = current.plan + stepDesc + "\n -> Reach WIN\nMOVES: " +
                            current.moves + transition.moves + finish.moves;
        std::vector<std::string> steps = solver.ParsePlan(current.plan + stepDesc + "\n -> Reach WIN");
        if (solver.IsRedundant(steps)) return false;
        solver.foundPlans.push_back(steps);
        return true;
    }

    LogicNode nextNode{transition.state, current.plan + stepDesc,
                       current.moves + transition.moves, lastBrokenRule};
    bool strategicallyUsefulRule = false;
    for (const Rule& rule : newMutableRules) {
        if (std::any_of(currentlyActive.begin(), currentlyActive.end(), [&](const Rule& old) {
            return old.noun == rule.noun && old.prop == rule.prop;
        })) continue;
        if (nextNode.lastFormedRule.empty()) nextNode.lastFormedRule = rule.ToString();
        if (rule.prop == TEXT_WIN || rule.prop == TEXT_YOU ||
            rule.prop == TEXT_PUSH || rule.prop == TEXT_MELT) strategicallyUsefulRule = true;
    }
    nextNode.preferBoardActions = strategicallyUsefulRule;
    if (strategicallyUsefulRule && preferredRuleTransition) {
        // An open, recoverable construction is good enough.
        // Commit to using it instead of retaining alternative
        // ways to arrange the same text in the outer queue.
        while (!solver.q.empty()) {
            solver.deferred.push_back(std::move(solver.q.front()));
            solver.q.pop_front();
        }
        solver.q.push_front(std::move(nextNode));
        std::cout << "  [Logic] Committed recoverable rule layout" << std::endl;
    } else if (strategicallyUsefulRule) {
        solver.q.push_front(std::move(nextNode));
    } else {
        solver.q.push_back(std::move(nextNode));
    }
    enqueuedUsefulTransition = enqueuedUsefulTransition || strategicallyUsefulRule;
    std::cout << "  [Logic] " << stepDesc.substr(1) << std::endl; // substr(1) to skip newline
    return false;
}
