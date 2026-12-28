#include "expansion.h"
#include "transitions.h"
#include "placement_search.h"
#include "pathfinding.h"
#include <algorithm>
#include <cmath>
#include <iostream>

bool LogicSolver::Expansion::TryUnlock() {
    std::set<int> movers;
    std::vector<std::pair<int,int>> targets;
    for (int cell=0; cell<s.grid.size(); ++cell) {
        for (auto obj : s.grid[cell].objects) {
            int e = obj.element;
            if (!(s.propertyMap[e] & (P_OPEN | P_SHUT))) continue;
            targets.emplace_back(cell,e);
            if (accessible[cell] && HasProp(s,e,P_PUSH)) movers.insert(e);
        }
    }
    if (movers.empty()) return false;
    bool found = false;
    // Prefer a breach near an unreachable goal. A farther target may
    // still be reachable after moving pushable blockers out of the way.
    std::vector<int> remote;
    for (int i=0;i<s.grid.size();++i)
        if (!accessible[i]) for (auto o:s.grid[i].objects)
            if (o.element==TEXT_WIN || HasProp(s,o.element,P_WIN)) remote.push_back(i);
    auto score=[&](int i) {
        int best=10000;
        for (int win:remote) best=(std::min)(best,abs(i%currentWidth-win%currentWidth)+abs(i/currentWidth-win/currentWidth));
        return best;
    };
    std::stable_sort(targets.begin(),targets.end(),[&](auto a,auto b){
        if (accessible[a.first]!=accessible[b.first]) return bool(accessible[a.first]);
        return score(a.first)<score(b.first);
    });
    for (int mover : movers) {
        for (auto [cell,target] : targets) {
            if (cancel && cancel->load()) return false;
            if (mover == target || !UnlockPair(s,mover,target)) continue;
            CollisionEvent hit{cell,mover,target,true};
            std::string step = "Push " + GetElementName(mover) + " into " + GetElementName(target);
            auto moves = SolveExactPlacements(s, {{mover,cell%currentWidth,cell/currentWidth}},
                {}, &hit, 5000, cancel, progress, "Trying: " + step);
            GameState next;
            if (moves.empty() || !ReplayConcreteMoves(s,moves,next,&hit) ||
                FindPlayerPos(next).first < 0 || !solver.visited.insert(GetLogicHash(next)).second) continue;
            solver.q.push_front({std::move(next), current.plan + "\n -> " + step, current.moves + moves});
            std::cout << "  [Logic] " << step << std::endl;
            found = true;
            auto reach=GetAccessibleCells(GetReachableCells(solver.q.front().state,FindAllPlayerPos(solver.q.front().state)));
            for (int win:remote) if (reach[win]) return true;
        }
    }
    return found;
}

// Extend a PUSH sentence with AND SINK, borrowing SINK from another
// object if necessary. Commit only after replaying the actual collision.
bool LogicSolver::Expansion::TrySinkHazard() {
    if (!movableInventory.count(TEXT_AND) || !textReachability.count(TEXT_SINK)) return false;
    std::vector<std::pair<int,int>> hazards;
    std::set<int> movers;
    for (int i = 0; i < s.grid.size(); ++i) {
        for (auto o : s.grid[i].objects) {
            int e = o.element;
            if (e >= TEXT_BABA) continue;
            if (accessible[i] && HasProp(s,e,P_PUSH)) movers.insert(e);
            if (HasProp(s,e,P_DEFEAT) && !(s.propertyMap[e] & (P_PUSH | P_STOP)))
                hazards.emplace_back(i,e);
        }
    }
    if (hazards.empty()) return false;
    for (const auto& r : currentLocs) {
        int mover = TextToElement(r.noun);
        if (r.prop != TEXT_PUSH || !movers.count(mover) || HasProp(s,mover,P_SINK)) continue;
        int dx = r.x3 != r.x2, dy = r.y3 != r.y2;
        int x = r.x3 + dx, y = r.y3 + dy;
        if (x+dx >= currentWidth || y+dy >= currentHeight) continue;
        std::set<int> reserved{r.y1*currentWidth+r.x1, r.y2*currentWidth+r.x2, r.y3*currentWidth+r.x3};
        auto ready = [&](const GameState& b) {
            return HasProp(b,mover,P_PUSH) && HasProp(b,mover,P_SINK);
        };
        std::string form = "Form " + GetSolverName(r.noun) + " IS PUSH AND SINK";
        auto moves = SolveExactPlacements(s, {{TEXT_AND,x,y},{TEXT_SINK,x+dx,y+dy}},
            ready, nullptr, 300, cancel, progress, "Trying: " + form, reserved);
        GameState prepared;
        if (cancel && cancel->load()) return false;
        if (moves.empty() || !ReplayConcreteMoves(s,moves,prepared) || !ready(prepared)) continue;
        for (auto [cell,target] : hazards) {
            CollisionEvent hit{cell,mover,target};
            std::string push = "Push " + GetElementName(mover) + " into " + GetElementName(target);
            auto path = SolveExactPlacements(prepared, {{mover,cell%currentWidth,cell/currentWidth}},
                {}, &hit, 300, cancel, progress, "Trying: " + push, reserved);
            if (cancel && cancel->load()) return false;
            GameState next;
            if (path.empty() || !ReplayConcreteMoves(prepared,path,next,&hit) ||
                FindPlayerPos(next).first < 0 || !solver.visited.insert(GetLogicHash(next)).second) continue;
            solver.q.push_front({std::move(next), current.plan + "\n -> " + form + "\n -> " + push,
                                 current.moves + moves + path});
            return true;
        }
    }
    return false;
}

std::string LogicSolver::Expansion::NeutralizeHazards() {
    // STRATEGY 5: Neutralize SINK or HAZARD
    // 1. Find reachable PUSH objects (Ammo)
    struct AmmoInfo { int x, y; int elem; bool isSink; };
    std::vector<AmmoInfo> ammoList;

    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            if(accessible[y*currentWidth+x]) {
                const Cell& c = GetCell(s, x, y);
                for(const auto& o : c.objects) {
                    if(HasProp(s, o.element, P_PUSH)) {
                        bool isSink = HasProp(s, o.element, P_SINK);
                        ammoList.push_back({x, y, o.element, isSink});
                    }
                }
            }
        }
    }

    bool playerIsMelt = false;
    for(int i=0; i<TEXT_BABA; i++) if((s.propertyMap[i] & P_YOU) && (s.propertyMap[i] & P_MELT)) playerIsMelt = true;

    // 2. Find Targets (Sink or Hazard)
    if (!ammoList.empty()) {
        std::vector<std::vector<bool>> ammoReach(ammoList.size());

        for(int y=0; y<currentHeight; y++) {
            for(int x=0; x<currentWidth; x++) {
                const Cell& c = GetCell(s, x, y);

                bool isSinkTarget = false;
                bool isHazardTarget = false;
                int targetElem = -1;

                for(const auto& o : c.objects) {
                    if(HasProp(s, o.element, P_SINK)) {
                        isSinkTarget = true;
                        targetElem = o.element;
                        break;
                    }
                    if(HasProp(s, o.element, P_DEFEAT)) {
                        isHazardTarget = true;
                        targetElem = o.element;
                        break;
                    }
                    if(playerIsMelt && HasProp(s, o.element, P_HOT)) {
                        isHazardTarget = true;
                        targetElem = o.element;
                        break;
                    }
                }

                if(isSinkTarget || isHazardTarget) {
                    // A PUSH target moves away and STOP prevents overlap.
                    if (HasProp(s, targetElem, P_PUSH) || HasProp(s, targetElem, P_STOP)) continue;
                    std::vector<std::pair<int, size_t>> candidates;
                    for(size_t k=0; k<ammoList.size(); k++) {
                        if (ammoList[k].x == x && ammoList[k].y == y) continue; // Don't push into self
                        if (isHazardTarget && !ammoList[k].isSink) continue; // Hazards require Sink Ammo

                        if (ammoReach[k].empty()) ammoReach[k] = GetPushableReach(s, ammoList[k].x, ammoList[k].y);

                        if (ammoReach[k][y * currentWidth + x]) {
                            candidates.emplace_back(std::abs(ammoList[k].x-x) + std::abs(ammoList[k].y-y), k);
                        }
                    }

                    std::sort(candidates.begin(), candidates.end());
                    std::set<int> tried;
                    for (const auto& candidate : candidates) {
                        const auto& a = ammoList[candidate.second];
                        if (!tried.insert(a.elem).second) continue;
                        if (cancel && cancel->load()) return "Solver cancelled";
                        CollisionEvent collision{y * currentWidth + x, isSinkTarget ? targetElem : a.elem,
                                            isSinkTarget ? a.elem : targetElem};
                        std::string action = isSinkTarget ? " into " : " to neutralize ";
                        std::string attempt = "Trying: Push " + GetElementName(a.elem) +
                                              action + GetElementName(targetElem);
                        std::string moves = SolveExactPlacements(
                            s, {{a.elem, x, y}}, {}, &collision, 5000,
                            cancel, progress, attempt);
                        ConcreteTransition transition;
                        GameState replayed;
                        if (!moves.empty() && moves != "Solver cancelled" &&
                            ReplayConcreteMoves(s, moves, replayed, &collision)) {
                            transition = {true, std::move(replayed), std::move(moves)};
                        }
                        if (!transition.found || transition.moves.empty()) continue;

                        std::string h = GetLogicHash(transition.state);
                        if(solver.visited.find(h) == solver.visited.end()) {
                            solver.visited.insert(h);
                            solver.q.push_front({transition.state,
                                          current.plan + "\n -> Push " + GetElementName(a.elem) + action + GetElementName(targetElem),
                                          current.moves + transition.moves});
                            std::cout << "  [Logic] Push " << GetElementName(a.elem) << action << GetElementName(targetElem) << std::endl;
                            break;
                        }
                    }
                }
            }
        }
    }
    return {};
}
