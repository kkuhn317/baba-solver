#include "expansion.h"
#include "transitions.h"
#include "pathfinding.h"
#include "heuristics.h"
#include "../movement.h"
#include <algorithm>
#include <iostream>

bool LogicSolver::Expansion::TryBoardPush() {
    size_t reachableBefore = static_cast<size_t>(
        std::count(reachable.begin(), reachable.end(), true));
    int heuristicBefore = GetHeuristic(s, nullptr);
    ConcreteTransition bestBoardAction;
    int bestBoardScore = 0;
    int bestPushedElement = -1;
    const int boardDx[] = {1, 0, -1, 0};
    const int boardDy[] = {0, 1, 0, -1};
    const char boardDirection[] = {'R', 'D', 'L', 'U'};

    for (int y = 0; y < currentHeight; ++y) {
        for (int x = 0; x < currentWidth; ++x) {
            if (!reachable[y * currentWidth + x]) continue;
            for (int direction = 0; direction < 4; ++direction) {
                int targetX = x + boardDx[direction];
                int targetY = y + boardDy[direction];
                if (targetX < 0 || targetX >= currentWidth ||
                    targetY < 0 || targetY >= currentHeight) continue;

                int pushedElement = -1;
                const Cell& targetCell = GetCell(s, targetX, targetY);
                for (const auto& object : targetCell.objects) {
                    if (HasProp(s, object.element, P_PUSH)) {
                        pushedElement = object.element;
                        break;
                    }
                }
                if (pushedElement < 0 ||
                    !CanMove(s, x, y, boardDx[direction], boardDy[direction])) continue;

                std::string walk;
                bool foundWalk = false;
                for (const auto& player : players) {
                    walk = GetWalkPath(s, player.first, player.second, x, y);
                    if (!walk.empty() || (player.first == x && player.second == y)) {
                        foundWalk = true;
                        break;
                    }
                }
                if (!foundWalk) continue;

                std::string moves = walk + boardDirection[direction];
                GameState candidate;
                if (!ReplayConcreteMoves(s, moves, candidate) ||
                    FindAllPlayerPos(candidate).empty()) continue;
                auto candidatePlayers = FindAllPlayerPos(candidate);
                auto candidateReachable = GetReachableCells(candidate, candidatePlayers);
                size_t reachableAfter = static_cast<size_t>(
                    std::count(candidateReachable.begin(), candidateReachable.end(), true));
                int heuristicAfter = GetHeuristic(candidate, nullptr);
                int score = static_cast<int>(reachableAfter -
                    (std::min)(reachableAfter, reachableBefore)) * 100;
                score += (std::max)(0, heuristicBefore - heuristicAfter) * 10;
                if (candidate.hasWon) score += 1000000;
                if (score > bestBoardScore) {
                    bestBoardScore = score;
                    bestPushedElement = pushedElement;
                    bestBoardAction = {true, std::move(candidate), std::move(moves)};
                }
            }
        }
    }

    if (bestBoardAction.found) {
        std::string action = "\n -> Push " + GetElementName(bestPushedElement) +
                             " to improve route";
        if (bestBoardAction.state.hasWon) {
            immediateSolution = current.plan + action + "\n -> Reach WIN\nMOVES: " +
                   current.moves + bestBoardAction.moves;
            return true;
        }
        std::string boardHash = GetLogicHash(bestBoardAction.state);
        if (solver.visited.insert(boardHash).second) {
            current.preferBoardActions = false;
            solver.deferred.push_back(current);
            solver.q.push_front({bestBoardAction.state, current.plan + action,
                          current.moves + bestBoardAction.moves, "", "", true});
            std::cout << "  [Logic] Push " << GetElementName(bestPushedElement)
                      << " to improve route" << std::endl;
            return true;
        }
    }
    return false;
}

void LogicSolver::Expansion::ClearBlockages() {
    // STRATEGY 6: Clear Blockage (Push Obstacle)
    // Look for lines of pushable objects where one side is reachable but the opposite side isn't.
    // Then push until the opposite side is reached and area is opened.
    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            if(reachable[y*currentWidth+x]) {
                int dx[] = {1, -1, 0, 0};
                int dy[] = {0, 0, 1, -1};

                for(int i=0; i<4; i++) {
                    // 1. Identify Stack
                    int tx = x + dx[i];
                    int ty = y + dy[i];
                    int len = 0;
                    int firstPushElem = -1;

                    while(tx >= 0 && tx < currentWidth && ty >= 0 && ty < currentHeight) {
                        const Cell& c = GetCell(s, tx, ty);
                        bool isPush = false;
                        for(const auto& o : c.objects) {
                            if(HasProp(s, o.element, P_PUSH)) {
                                isPush = true;
                                if(len == 0) firstPushElem = o.element;
                            }
                        }
                        if(isPush) {
                            len++;
                            tx += dx[i];
                            ty += dy[i];
                        } else {
                            break;
                        }
                    }

                    if(len == 0) continue;

                    // tx, ty is now the cell AFTER the stack (The "Opposite Side")
                    int targetX = tx;
                    int targetY = ty;

                    // Check bounds
                    if(targetX < 0 || targetX >= currentWidth || targetY < 0 || targetY >= currentHeight) continue;

                    // Check if opposite side is ALREADY reachable (if so, no need to clear this specific line)
                    if(reachable[targetY*currentWidth + targetX]) continue;

                    // Try pushing
                    if(CanMove(s, x, y, dx[i], dy[i])) {
                        auto pathIsOpen = [&](const GameState& candidate) {
                            auto candidatePlayers = FindAllPlayerPos(candidate);
                            if (candidatePlayers.empty()) return false;
                            auto candidateReachable = GetReachableCells(candidate, candidatePlayers);
                            return candidateReachable[targetY * currentWidth + targetX] != false;
                        };
                        ConcreteTransition transition = FindConcreteTransition(
                            s, pathIsOpen, 30, 40000, {}, cancel, progress,
                            "Clear path");
                        if (!transition.found || transition.moves.empty()) continue;

                        std::string h = GetLogicHash(transition.state);
                        if (solver.visited.find(h) == solver.visited.end()) {
                            solver.visited.insert(h);
                            solver.q.push_front({transition.state,
                                          current.plan + "\n -> Push " + GetElementName(firstPushElem) + " to clear path",
                                          current.moves + transition.moves});
                            std::cout << "  [Logic] Legal moves cleared path to ("
                                      << targetX << "," << targetY << ")" << std::endl;
                        }
                    }
                }
            }
        }
    }
}
