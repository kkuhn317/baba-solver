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
    const std::string& lastBrokenRule, bool relocating) {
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
        if (relocating && !IsRuleActive(candidate, newMutableRules.back())) return false;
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
        const auto& target = newMutableRules.back();
        const int partner = target.prop == TEXT_YOU ? TEXT_WIN : target.prop == TEXT_WIN ? TEXT_YOU : -1;
        std::set<int> reserved;
        for (const auto& r : currentLocs) {
            if (r.noun != target.noun || r.prop != partner) continue;
            reserved.insert(r.y1*currentWidth+r.x1);
            reserved.insert(r.y2*currentWidth+r.x2);
            reserved.insert(r.y3*currentWidth+r.x3);
        }
        // Try spare words before borrowing from another rule. Relocation
        // deliberately reuses active words, so only protect its partner.
        std::string moves;
        // Feed a pair into a narrow sentence from the side. Stage both
        // words in reading order before pushing them together.
        if (placements.size() == 2 && std::get<0>(placements[1]) == TEXT_AND) {
            auto [noun,x,y] = placements[0];
            auto [word,u,v] = placements[1];
            int dx = u-x, dy = v-y;
            if (((dx == 1 && dy == 0) || (dx == 0 && dy == 1)) && x >= 2*dx && y >= 2*dy) {
                auto stage = SolveExactPlacements(s, {{noun,x-2*dx,y-2*dy},{word,x-dx,y-dy}},
                    [](const GameState&) { return true; }, nullptr, 100, cancel, progress, currentAttempt);
                GameState staged;
                if (!stage.empty() && stage != "Solver cancelled" && ReplayConcreteMoves(s,stage,staged)) {
                    auto finish = SolveExactPlacements(staged, placements, goal, nullptr, 100,
                                                       cancel, progress, currentAttempt);
                    if (!finish.empty() && finish != "Solver cancelled") moves = stage + finish;
                }
            }
        }
        // In dense fields try carrying text through existing gaps before
        // expanding all ways to rearrange the surrounding pushable pieces.
        auto stationary = reserved;
        for (int cell = 0; cell < static_cast<int>(s.grid.size()); ++cell) {
            for (const auto& object : s.grid[cell].objects)
                if (object.element < TEXT_BABA && HasProp(s, object.element, P_PUSH))
                    stationary.insert(cell);
        }
        if (moves.empty() && stationary.size() >= reserved.size() + 8) {
            moves = SolveExactPlacements(s, placements, [&](const GameState& b) {
                return goal(b) && (reserved.empty() || IsRuleActive(b, {target.noun, partner}));
            }, nullptr, 600, cancel, progress, currentAttempt, stationary);
        }
        if (moves.empty() && !relocating && reserved.empty()) {
            bool haveSpares = true;
            for (const auto& [word, x, y] : placements) {
                if (!HasElementAt(s, word, y * currentWidth + x) && !movableInventory.count(word))
                    haveSpares = false;
            }
            if (haveSpares && !usedRuleCoords.empty())
                moves = SolveExactPlacements(s, placements, goal, nullptr, 300, cancel,
                                             progress, currentAttempt, usedRuleCoords);
        }
        if (moves.empty() && !reserved.empty()) {
            moves = SolveExactPlacements(s, placements, [&](const GameState& b) {
                return goal(b) && IsRuleActive(b, {target.noun, partner});
            }, nullptr, 5000, cancel, progress, currentAttempt, reserved);
        }
        if (moves.empty()) moves = SolveExactPlacements(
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
    bool strategicallyUsefulRule = relocating;
    for (const Rule& rule : newMutableRules) {
        if (std::any_of(currentlyActive.begin(), currentlyActive.end(), [&](const Rule& old) {
            return old.noun == rule.noun && old.prop == rule.prop;
        })) continue;
        if (nextNode.lastFormedRule.empty()) nextNode.lastFormedRule = rule.ToString();
        if (IsNoun(rule.prop)) {
            int props = transition.state.propertyMap[TextToElement(rule.prop)];
            if ((props & P_PUSH) && (props & (P_OPEN | P_SHUT))) strategicallyUsefulRule = true;
        }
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
