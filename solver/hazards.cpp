#include "expansion.h"
#include "transitions.h"
#include "placement_search.h"
#include "pathfinding.h"
#include <algorithm>
#include <cmath>
#include <iostream>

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
    for(int i=0; i<100; i++) if((s.propertyMap[i] & P_YOU) && (s.propertyMap[i] & P_MELT)) playerIsMelt = true;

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
                        SinkEvent collision{y * currentWidth + x, isSinkTarget ? targetElem : a.elem,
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
