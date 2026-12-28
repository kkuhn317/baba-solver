#include "expansion.h"
#include "pathfinding.h"
#include "placement_search.h"
#include "search_node.h"
#include "transitions.h"
#include "../movement.h"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace {
struct Direction { int x, y; char key; };
constexpr Direction dirs[] = {{1,0,'R'}, {0,1,'D'}, {-1,0,'L'}, {0,-1,'U'}};

int At(int x, int y) {
    return x < 0 || x >= currentWidth || y < 0 || y >= currentHeight ? -1 : y*currentWidth+x;
}

int SingleObject(const GameState& board, int cell) {
    if (cell < 0 || board.grid[cell].objects.size() != 1) return -1;
    return board.grid[cell].objects.front().element;
}
}

// Look across a straight barrier into a separate walking region. Only
// consider a breach if it would expose text that we cannot already use.
bool LogicSolver::Expansion::TryCorridor() {
    if (players.size() != 1 || MultiplePlayers(s)) return false;
    std::vector<int> remote;
    for (int i = 0; i < static_cast<int>(s.grid.size()); ++i)
        if (!accessible[i] && SingleObject(s, i) >= TEXT_BABA) remote.push_back(i);
    if (remote.empty()) return false;

    std::map<int, std::set<int>> solid;
    ConcreteTransition best;
    int bestScore = 0;
    std::string action;
    auto [px, py] = players.front();
    for (int pos = 0; pos < static_cast<int>(s.grid.size()); ++pos) {
        if (!reachable[pos]) continue;
        if (cancel && cancel->load()) return false;
        int x = pos % currentWidth, y = pos / currentWidth;
        for (int d = 0; d < 4; ++d) {
            auto forward = dirs[d];
            int bx = x + forward.x, by = y + forward.y;
            int element = SingleObject(s, At(bx,by));
            if (element < 0 || element >= TEXT_BABA) continue;
            int outside = At(bx + forward.x, by + forward.y);
            if (outside < 0 || reachable[outside] || !s.grid[outside].objects.empty()) continue;
            if (!HasProp(s, element, P_PUSH) && !HasProp(s, element, P_STOP)) continue;
            for (int turn : {1,3}) {
                auto side = dirs[(d + turn) % 4];
                // Space for a word and a player on either side.
                if (SingleObject(s, At(bx+side.x,by+side.y)) != element ||
                    SingleObject(s, At(bx+2*side.x,by+2*side.y)) != element) continue;
                if (!HasProp(s, element, P_PUSH)) {
                    solid[element].insert(At(bx,by));
                    continue;
                }
                if (!CanMove(s,x,y,forward.x,forward.y)) continue;
                auto moves = GetWalkPath(s,px,py,x,y) + forward.key;
                GameState board;
                if (!ReplayConcreteMoves(s,moves,board) ||
                    FindPlayerPos(board) != std::make_pair(bx,by)) continue;
                // Push a single piece outward, then slide the adjoining
                // chain sideways. Stop once there is ample turning room.
                for (int width = 2; width <= 6; ++width) {
                    int cx = bx + (width-2)*side.x, cy = by + (width-2)*side.y;
                    if (SingleObject(board, At(cx+side.x,cy+side.y)) != element ||
                        !CanMove(board,cx,cy,side.x,side.y)) break;
                    board = MakeMove(board,side.x,side.y);
                    moves += side.key;
                    if (FindPlayerPos(board) != std::make_pair(cx+side.x,cy+side.y)) break;
                    if (width < 3) continue;
                    auto reach = GetReachableCells(board,FindAllPlayerPos(board));
                    int exit = At(cx+forward.x,cy+forward.y);
                    if (exit < 0 || !reach[exit]) continue;
                    auto access = GetAccessibleCells(reach);
                    int distance = currentWidth + currentHeight;
                    bool exposed = false;
                    for (int t : remote) {
                        if (!access[t] || SingleObject(board,t) != SingleObject(s,t)) continue;
                        exposed = true;
                        distance = (std::min)(distance, std::abs(t%currentWidth-cx) + std::abs(t/currentWidth-cy));
                    }
                    if (!exposed) continue;
                    // Prefer gaps that leave room to maneuver at the far end.
                    int clearance = 0;
                    for (int j = 1; j <= 2; ++j) {
                        int edge = At(cx + j*side.x + forward.x, cy + j*side.y + forward.y);
                        if (edge >= 0 && reach[edge]) ++clearance;
                    }
                    int score = 100*width + 10*clearance - 4*distance - static_cast<int>(moves.size());
                    if (score <= bestScore || solver.visited.count(GetLogicHash(board))) continue;
                    bestScore = score;
                    best = {true,board,moves};
                    action = "Open corridor through " + GetElementName(element);
                }
            }
        }
    }

    // Reuse an existing noun and IS. A pushable replacement lets us
    // clear a corridor later. A passable replacement must expose text now.
    if (!best.found) {
        for (const auto& r : currentLocs) {
            int from = TextToElement(r.noun);
            if (!solid.count(from) || !accessible[r.y3*currentWidth+r.x3]) continue;
            for (const auto& rule : potentialRules) {
                if (rule.noun != r.noun || !IsNoun(rule.prop) || rule.prop == rule.noun ||
                    !textReachability.count(rule.prop)) continue;
                bool pushable = HasProp(s,TextToElement(rule.prop),P_PUSH);
                if (!pushable) {
                    // Breaking STOP alone leaves a lethal barrier. Moving
                    // the new noun can also break its own STOP rule.
                    if (r.prop != TEXT_STOP ||
                        !(s.propertyMap[from] & (P_DEFEAT | P_SINK))) continue;
                    const auto& masks = textReachability.at(rule.prop);
                    if (std::none_of(masks.begin(), masks.end(), [&](const auto& mask) {
                        return mask[At(r.x3,r.y3)];
                    })) continue;
                }
                action = "Form " + GetSolverName(rule.noun) + " IS " + GetSolverName(rule.prop);
                auto converted = [&](const GameState& b) {
                    int to = TextToElement(rule.prop);
                    if (!IsRuleActive(b,rule)) return false;
                    auto positions = FindAllPlayerPos(b);
                    if (positions.empty()) return false;
                    const auto& barrier = solid.at(from);
                    if (std::none_of(barrier.begin(), barrier.end(),
                        [&](int cell) { return SingleObject(b,cell) == to; })) return false;
                    if (pushable) return HasProp(b,to,P_PUSH);
                    auto after = GetAccessibleCells(GetReachableCells(b,positions));
                    for (int cell : remote)
                        if (after[cell] && SingleObject(b,cell) == SingleObject(s,cell)) return true;
                    return false;
                };
                std::set<int> reserved;
                if (!pushable) reserved = {At(r.x1,r.y1), At(r.x2,r.y2)};
                auto moves = SolveExactPlacements(s, {{rule.prop,r.x3,r.y3}}, converted, nullptr,
                                                  300,cancel,progress,"Trying: "+action,reserved);
                if (cancel && cancel->load()) return false;
                GameState board;
                if (moves.empty() || !ReplayConcreteMoves(s,moves,board) || !converted(board) ||
                    solver.visited.count(GetLogicHash(board))) continue;
                best = {true,std::move(board),std::move(moves)};
                break;
            }
            if (best.found) break;
        }
    }
    if (!best.found) return false;
    if (progress) progress(best.state, {action, "clearing path"});
    if (cancel && cancel->load()) return false;
    solver.visited.insert(GetLogicHash(best.state));
    solver.q.push_front({std::move(best.state), current.plan + "\n -> " + action, current.moves + best.moves});
    std::cout << "  [Logic] " << action << std::endl;
    return true;
}
