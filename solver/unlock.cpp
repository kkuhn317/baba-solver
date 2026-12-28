#include "expansion.h"
#include "heuristics.h"
#include "pathfinding.h"
#include "placement_search.h"
#include "transitions.h"
#include <algorithm>
#include <iostream>

// Combine two rules around one IS, or extend a fixed rule at its noun.
bool LogicSolver::Expansion::PrepareUnlock() {
    std::map<int, std::vector<int>> positions;
    for (int i = 0; i < s.grid.size(); ++i)
        for (auto o : s.grid[i].objects)
            positions[o.element].push_back(i);
    if (!positions.count(TEXT_OPEN) || !positions.count(TEXT_SHUT)) return false;
    using Spots = std::vector<std::tuple<int, int, int>>;
    auto queue = [&](const std::string &step, const std::string &moves, GameState &board) {
        if (!solver.visited.insert(GetLogicHash(board)).second) return false;
        solver.q.push_front({std::move(board), current.plan + "\n -> " + step, current.moves + moves});
        std::cout << "  [Logic] " << step << std::endl;
        return true;
    };
    auto present = [&](int element) {
        for (int i : positions[element])
            if (accessible[i]) return true;
        return false;
    };
    // Once through the barrier, try a walkable win before spending more
    // objects on locks. A DEFEAT noun must lose that property as well.
    if (present(TEXT_WIN)) {
        for (const auto &r : currentLocs) {
            if (r.prop != TEXT_DEFEAT || !present(TextToElement(r.noun))) continue;
            int obj = TextToElement(r.noun);
            auto goal = [&](const GameState &b) {
                return HasProp(b, obj, P_WIN) && !HasProp(b, obj, P_DEFEAT);
            };
            for (int dx : {0, 1}) {
                int dy = 1 - dx;
                int x = r.x1, y = r.y1;
                if (x < dx || y < dy || x + dx >= currentWidth || y + dy >= currentHeight) continue;
                std::string label = "Replace " + GetSolverName(r.noun) + " IS DEFEAT with WIN";
                auto clear = SolveExactPlacements(
                    s, {{r.noun, x - dx, y - dy}},
                    [&](const GameState &b) { return !HasProp(b, obj, P_DEFEAT); }, nullptr, 60, cancel,
                    progress, "Trying: " + label);
                GameState board;
                if (clear.empty() || !ReplayConcreteMoves(s, clear, board)) continue;
                auto link = SolveExactPlacements(
                    board, {{TEXT_WIN, x + dx, y + dy}}, [](const GameState &) { return true; }, nullptr, 120,
                    cancel, progress, "Trying: place WIN");
                GameState linked;
                if (link.empty() || !ReplayConcreteMoves(board, link, linked)) continue;
                for (int source : positions[TEXT_IS]) {
                    if (!accessible[source]) continue;
                    int sx = source % currentWidth, sy = source / currentWidth;
                    int ax = dx ? x : sx, ay = dx ? sy : y;
                    if (ax == x && ay == y) continue;
                    auto align = SolveExactPlacements(
                        linked, {{TEXT_IS, ax, ay}}, [](const GameState &) { return true; }, nullptr, 20,
                        cancel, progress, "Trying: align IS");
                    GameState aligned;
                    if (align.empty() || !ReplayConcreteMoves(linked, align, aligned)) continue;
                    auto finish = SolveExactPlacements(aligned, {{TEXT_IS, x, y}}, goal, nullptr, 60, cancel,
                                                       progress, "Trying: place IS");
                    GameState next;
                    if (!finish.empty() && ReplayConcreteMoves(aligned, finish, next) && goal(next) &&
                        queue(label, clear + link + align + finish, next))
                        return true;
                }
            }
        }
    }
    for (int i = 0; i < s.grid.size(); ++i) {
        if (!accessible[i]) continue;
        for (auto o : s.grid[i].objects) {
            if (!HasProp(s, o.element, P_WIN) || HasProp(s, o.element, P_PUSH) ||
                HasProp(s, o.element, P_STOP))
                continue;
            if (s.grid[i].objects.size() < 2) continue;
            auto finish = FindConcreteTransition(
                s, [](const GameState &t) { return t.hasWon; }, currentWidth + currentHeight, 1500, {},
                cancel, progress, "Clear WIN tile");
            if (finish.found && queue("Clear WIN tile", finish.moves, finish.state)) return true;
        }
    }
    for (const auto &lock : currentLocs) {
        int barrier = TextToElement(lock.noun);
        if (lock.prop != TEXT_STOP || !positions.count(barrier)) continue;
        // If an accessible lock already has one property, the other can
        // destroy it directly, without requiring another physical key.
        for (const auto &r : currentLocs) {
            if (r.noun != lock.noun || (r.prop != TEXT_OPEN && r.prop != TEXT_SHUT)) continue;
            if (!accessible[r.y1 * currentWidth + r.x1]) continue;
            int property = r.prop == TEXT_SHUT ? TEXT_OPEN : TEXT_SHUT;
            if (!present(property)) continue;
            int dx = r.y1 != r.y2, dy = 1 - dx, x = r.x1, y = r.y1;
            if (x + 2 * dx >= currentWidth || y + 2 * dy >= currentHeight) continue;
            auto goal = [&](const GameState &board) {
                return IsRuleActive(board, {r.noun, r.prop}) && IsRuleActive(board, {r.noun, property}) &&
                       FindPlayerPos(board).first >= 0;
            };
            auto step = "Form " + GetSolverName(r.noun) + " IS " + GetSolverName(property);
            auto moves = SolveExactPlacements(
                s, {{TEXT_IS, x + dx, y + dy}, {property, x + 2 * dx, y + 2 * dy}}, goal, nullptr, 500,
                cancel, progress, "Trying: " + step,
                {y * currentWidth + x, r.y2 * currentWidth + r.x2, r.y3 * currentWidth + r.x3});
            GameState next;
            if (!moves.empty() && ReplayConcreteMoves(s, moves, next) && goal(next) &&
                queue(step, moves, next))
                return true;
        }
        // A fixed STOP rule can still share its noun with a perpendicular
        // property. Pair it with an existing PUSH rule the same way.
        for (const auto &pushed : currentLocs) {
            if (pushed.prop != TEXT_PUSH || pushed.noun == lock.noun || !present(TextToElement(pushed.noun)))
                continue;
            if (!accessible[lock.y1 * currentWidth + lock.x1]) continue;
            for (auto [word, opposite] : {std::pair{TEXT_SHUT, TEXT_OPEN}, std::pair{TEXT_OPEN, TEXT_SHUT}}) {
                Rule a{lock.noun, word}, b{pushed.noun, opposite};
                if (IsRuleActive(s, a) && IsRuleActive(s, b)) continue;
                GameState next = s;
                std::string moves, step;
                for (const auto &r : currentlyActive) {
                    if (r.prop != opposite || r.noun == pushed.noun) continue;
                    auto cleared = FindConcreteTransition(
                        s, [&](const GameState &t) { return !IsRuleActive(t, r); }, 15, 200, {}, cancel,
                        progress, "Free " + GetSolverName(opposite));
                    if (!cleared.found) continue;
                    next = std::move(cleared.state);
                    moves = cleared.moves;
                    step = "Break " + GetSolverName(r.noun) + " IS " + GetSolverName(r.prop);
                    break;
                }
                auto extend = [&](const RuleLoc &anchor, const Rule &rule) {
                    if (IsRuleActive(next, rule)) return true;
                    int dx = anchor.y1 != anchor.y2, dy = 1 - dx;
                    int x = anchor.x1, y = anchor.y1;
                    if (x + 2 * dx >= currentWidth || y + 2 * dy >= currentHeight ||
                        !accessible[(y + dy) * currentWidth + x + dx] ||
                        !accessible[(y + 2 * dy) * currentWidth + x + 2 * dx] || !present(rule.prop))
                        return false;
                    auto label = "Form " + GetSolverName(rule.noun) + " IS " + GetSolverName(rule.prop);
                    auto part = SolveExactPlacements(
                        next,
                        {{TEXT_IS, x + dx, y + dy}, {rule.prop, x + 2 * dx, y + 2 * dy}, {rule.noun, x, y}},
                        [&](const GameState &board) { return IsRuleActive(board, rule); }, nullptr, 500,
                        cancel, progress, "Trying: " + label,
                        usedRuleCoords.count(y * currentWidth + x) ? std::set<int>{y * currentWidth + x}
                                                                   : std::set<int>{});
                    GameState replay;
                    if (part.empty() || !ReplayConcreteMoves(next, part, replay) ||
                        !IsRuleActive(replay, rule))
                        return false;
                    next = std::move(replay);
                    moves += part;
                    if (!step.empty()) step += "\n -> ";
                    step += label;
                    return true;
                };
                if (extend(pushed, b) && extend(lock, a) && IsRuleActive(next, a) && IsRuleActive(next, b) &&
                    IsRuleActive(next, {pushed.noun, TEXT_PUSH}) && queue(step, moves, next))
                    return true;
            }
        }
        for (auto [word, opposite] : {std::pair{TEXT_OPEN, TEXT_SHUT}, std::pair{TEXT_SHUT, TEXT_OPEN}}) {
            if (!movableInventory.count(TEXT_PUSH)) continue;
            if (!IsRuleActive(s, {lock.noun, opposite})) continue;
            for (auto &[noun, cells] : positions) {
                if (!IsNoun(noun) || noun == lock.noun || !present(TextToElement(noun))) continue;
                if (cells.size() < 2 || !present(word) || !present(TEXT_PUSH)) continue;
                if (IsRuleActive(s, {noun, word}) && IsRuleActive(s, {noun, TEXT_PUSH})) continue;
                auto goal = [&](const GameState &b) {
                    return IsRuleActive(b, {noun, word}) && IsRuleActive(b, {noun, TEXT_PUSH}) &&
                           IsRuleActive(b, {lock.noun, opposite});
                };
                std::vector<std::pair<int, Spots>> layouts;
                for (int i = 0; i < s.grid.size(); ++i) {
                    int x = i % currentWidth, y = i / currentWidth;
                    if (!x || !y || x + 1 >= currentWidth || y + 1 >= currentHeight) continue;
                    for (int right : {int(word), int(TEXT_PUSH)}) {
                        Spots spots = {{noun, x - 1, y},
                                       {noun, x, y - 1},
                                       {TEXT_IS, x, y},
                                       {right, x + 1, y},
                                       {right == word ? TEXT_PUSH : word, x, y + 1}};
                        int cost = 0;
                        for (auto [elem, tx, ty] : spots) {
                            int distance = 1000;
                            if (accessible[ty * currentWidth + tx] &&
                                !HasElementAt(s, barrier, ty * currentWidth + tx))
                                for (int src : positions[elem])
                                    if (accessible[src])
                                        distance = (std::min)(distance, abs(src % currentWidth - tx) +
                                                                            abs(src / currentWidth - ty));
                            cost += distance;
                        }
                        if (cost < 1000) layouts.emplace_back(cost, spots);
                    }
                }
                std::sort(layouts.begin(), layouts.end());
                std::string step = "Form " + GetSolverName(noun) + " IS PUSH and " + GetSolverName(noun) +
                                   " IS " + GetSolverName(word);
                for (size_t i = 0; i < layouts.size() && i < 6; ++i) {
                    auto moves = SolveExactPlacements(s, layouts[i].second, goal, nullptr, 500, cancel,
                                                      progress, "Trying: " + step);
                    GameState next;
                    if (!moves.empty() && ReplayConcreteMoves(s, moves, next) && goal(next) &&
                        queue(step, moves, next))
                        return true;
                }
            }
        }
    }
    return false;
}
