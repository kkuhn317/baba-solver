#include "heuristics.h"
#include <algorithm>
#include <queue>
#include <set>
#include <cmath>
#include <limits>
#include <functional>

std::vector<int> BuildReversePushDistances(const std::vector<bool>& blocked, int target) {
    const int unreachable = 1000000;
    std::vector<int> distance(currentWidth * currentHeight, unreachable);
    if (target < 0 || target >= static_cast<int>(distance.size()) || blocked[target]) return distance;

    std::queue<int> pending;
    distance[target] = 0;
    pending.push(target);
    const int dx[] = {1, -1, 0, 0};
    const int dy[] = {0, 0, 1, -1};

    while (!pending.empty()) {
        int cell = pending.front();
        pending.pop();
        int x = cell % currentWidth;
        int y = cell / currentWidth;
        for (int i = 0; i < 4; ++i) {
            int previousX = x - dx[i];
            int previousY = y - dy[i];
            int playerX = previousX - dx[i];
            int playerY = previousY - dy[i];
            if (previousX < 0 || previousX >= currentWidth || previousY < 0 || previousY >= currentHeight) continue;
            if (playerX < 0 || playerX >= currentWidth || playerY < 0 || playerY >= currentHeight) continue;
            int previous = previousY * currentWidth + previousX;
            int player = playerY * currentWidth + playerX;
            if (blocked[previous] || blocked[player]) continue;
            if (distance[previous] > distance[cell] + 1) {
                distance[previous] = distance[cell] + 1;
                pending.push(previous);
            }
        }
    }
    return distance;
}

RuleSearchContext BuildRuleSearchContext(const GameState& state, int noun, int prop) {
    RuleSearchContext context;
    context.noun = noun;
    context.prop = prop;
    context.blocked.assign(currentWidth * currentHeight, false);

    for (int y = 0; y < currentHeight; ++y) {
        for (int x = 0; x < currentWidth; ++x) {
            const Cell& cell = GetCell(state, x, y);
            for (const auto& object : cell.objects) {
                if (HasProp(state, object.element, P_STOP) &&
                    !HasProp(state, object.element, P_PUSH)) {
                    context.blocked[y * currentWidth + x] = true;
                    break;
                }
            }
        }
    }

    const int directions[2][2] = {{1, 0}, {0, 1}};
    for (const auto& direction : directions) {
        int dx = direction[0], dy = direction[1];
        for (int y = 0; y < currentHeight - 2 * dy; ++y) {
            for (int x = 0; x < currentWidth - 2 * dx; ++x) {
                RuleGoalLayout layout{{y * currentWidth + x,
                                       (y + dy) * currentWidth + x + dx,
                                       (y + 2 * dy) * currentWidth + x + 2 * dx}, 0};
                if (context.blocked[layout.cells[0]] || context.blocked[layout.cells[1]] ||
                    context.blocked[layout.cells[2]]) continue;

                // Prefer rules assembled where their words can be recovered
                // later. A word has an escape when both its destination and
                // the player's pushing position are open and outside the
                // other two cells of the completed rule.
                const int escapeDx[] = {1, -1, 0, 0};
                const int escapeDy[] = {0, 0, 1, -1};
                for (int role = 0; role < 3; ++role) {
                    int cell = layout.cells[role];
                    int cellX = cell % currentWidth;
                    int cellY = cell / currentWidth;
                    int escapeOptions = 0;
                    for (int direction = 0; direction < 4; ++direction) {
                        int destinationX = cellX + escapeDx[direction];
                        int destinationY = cellY + escapeDy[direction];
                        int playerX = cellX - escapeDx[direction];
                        int playerY = cellY - escapeDy[direction];
                        if (destinationX < 0 || destinationX >= currentWidth ||
                            destinationY < 0 || destinationY >= currentHeight ||
                            playerX < 0 || playerX >= currentWidth ||
                            playerY < 0 || playerY >= currentHeight) continue;
                        int destination = destinationY * currentWidth + destinationX;
                        int player = playerY * currentWidth + playerX;
                        if (context.blocked[destination] || context.blocked[player]) continue;
                        bool occupiedByRule = false;
                        for (int other = 0; other < 3; ++other) {
                            if (other != role &&
                                (layout.cells[other] == destination || layout.cells[other] == player)) {
                                occupiedByRule = true;
                            }
                        }
                        if (!occupiedByRule) ++escapeOptions;
                    }
                    if (escapeOptions == 0) layout.recoveryPenalty += 20;
                    else if (escapeOptions == 1) layout.recoveryPenalty += 4;
                }
                context.layouts.push_back(layout);
                for (int cell : layout.cells) {
                    if (context.reverseDistances.find(cell) == context.reverseDistances.end()) {
                        context.reverseDistances[cell] = BuildReversePushDistances(context.blocked, cell);
                    }
                }
            }
        }
    }

    const int roles[3] = {noun, TEXT_IS, prop};
    std::map<int, int> options;
    for (int role = 0; role < 3; ++role) options[roles[role]] = 0;
    for (const auto& layout : context.layouts) {
        for (int role = 0; role < 3; ++role) {
            const auto& distances = context.reverseDistances.at(layout.cells[role]);
            for (int y = 0; y < currentHeight; ++y) {
                for (int x = 0; x < currentWidth; ++x) {
                    const Cell& cell = GetCell(state, x, y);
                    for (const auto& object : cell.objects) {
                        if (object.element == roles[role] && distances[y * currentWidth + x] < 1000000) {
                            options[roles[role]]++;
                        }
                    }
                }
            }
        }
    }
    // Parenthesized form avoids collision with Windows' max macro under MSVC.
    int fewestOptions = (std::numeric_limits<int>::max)();
    for (const auto& option : options) {
        if (option.second > 0 && option.second < fewestOptions) {
            fewestOptions = option.second;
            context.constrainedElement = option.first;
        }
    }

    int bestRecoveryPenalty = (std::numeric_limits<int>::max)();
    for (const auto& layout : context.layouts) {
        bestRecoveryPenalty = (std::min)(bestRecoveryPenalty, layout.recoveryPenalty);
    }
    context.bestRecoveryPenalty = bestRecoveryPenalty;

    // Mark cells that lie on at least one reverse-push route no longer than
    // the source word's route to a matching goal slot. Pushable objects in
    // these cells are relevant blockers even when they are not rule words.
    // The focused phase only targets the most recoverable layouts; cramped
    // arrangements remain available through the unrestricted fallback.
    context.routeCells.assign(currentWidth * currentHeight, false);
    for (const auto& layout : context.layouts) {
        if (layout.recoveryPenalty > bestRecoveryPenalty + 2) continue;
        for (int role = 0; role < 3; ++role) {
            const auto& distances = context.reverseDistances.at(layout.cells[role]);
            for (int y = 0; y < currentHeight; ++y) {
                for (int x = 0; x < currentWidth; ++x) {
                    const Cell& sourceCell = GetCell(state, x, y);
                    bool hasRoleWord = false;
                    for (const auto& object : sourceCell.objects) {
                        if (object.element == roles[role]) { hasRoleWord = true; break; }
                    }
                    if (!hasRoleWord) continue;
                    int sourceDistance = distances[y * currentWidth + x];
                    if (sourceDistance >= 1000000) continue;
                    for (size_t cell = 0; cell < distances.size(); ++cell) {
                        if (distances[cell] <= sourceDistance) context.routeCells[cell] = true;
                    }
                }
            }
        }
    }
    return context;
}

int GetRulePushHeuristic(const GameState& state, const RuleSearchContext& context) {
    const int unreachable = 1000000;
    struct Occurrence { int element; int cell; int id; };
    std::vector<Occurrence> occurrences;
    int occurrenceId = 0;
    for (int y = 0; y < currentHeight; ++y) {
        for (int x = 0; x < currentWidth; ++x) {
            const Cell& cell = GetCell(state, x, y);
            for (const auto& object : cell.objects) {
                if (object.element == context.noun || object.element == TEXT_IS || object.element == context.prop) {
                    occurrences.push_back({object.element, y * currentWidth + x, occurrenceId++});
                }
            }
        }
    }

    const int roles[3] = {context.noun, TEXT_IS, context.prop};
    int best = unreachable;
    for (const auto& layout : context.layouts) {
        std::function<void(int, int, std::set<int>&)> assign = [&](int role, int cost, std::set<int>& used) {
            if (cost >= best) return;
            if (role == 3) { best = (std::min)(best, cost + layout.recoveryPenalty); return; }
            const auto& distances = context.reverseDistances.at(layout.cells[role]);
            for (const auto& occurrence : occurrences) {
                if (occurrence.element != roles[role] || used.count(occurrence.id)) continue;
                int distance = distances[occurrence.cell];
                if (distance >= unreachable) continue;
                used.insert(occurrence.id);
                assign(role + 1, cost + distance, used);
                used.erase(occurrence.id);
            }
        };
        std::set<int> used;
        assign(0, 0, used);
    }
    return best >= unreachable ? 1000 : best;
}

int GetHeuristic(const GameState& state, const RuleSearchContext* ruleContext) {
    std::vector<std::pair<int,int>> players;
    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            const Cell& c = GetCell(state, x, y);
            for(auto& obj : c.objects) {
                if(HasProp(state, obj.element, P_YOU)) {
                    players.push_back({x, y});
                }
            }
        }
    }
    if (players.empty()) return 1000;

    int minDist = 1000;

    if (ruleContext) {
        return GetRulePushHeuristic(state, *ruleContext);
    } else {
        for(int y=0; y<currentHeight; y++) {
            for(int x=0; x<currentWidth; x++) {
                const Cell& c = GetCell(state, x, y);
                for(auto& obj : c.objects) {
                    if(HasProp(state, obj.element, P_WIN)) {
                        for(auto& p : players) {
                            int d = std::abs(p.first - x) + std::abs(p.second - y);
                            if (d < minDist) minDist = d;
                        }
                    }
                }
            }
        }
    }
    return (minDist == 1000) ? 0 : minDist;
}

bool IsBoardCorner(int x, int y) {
    bool horizontalBoundary = (x == 0 || x == currentWidth - 1);
    bool verticalBoundary = (y == 0 || y == currentHeight - 1);
    return horizontalBoundary && verticalBoundary;
}

bool IsGoalCellForElement(const RuleSearchContext& context, int element, int cell) {
    const int roles[3] = {context.noun, TEXT_IS, context.prop};
    for (const auto& layout : context.layouts) {
        for (int role = 0; role < 3; ++role) {
            if (roles[role] == element && layout.cells[role] == cell) return true;
        }
    }
    return false;
}

bool HasElementAt(const GameState& state, int element, int cell) {
    int x = cell % currentWidth;
    int y = cell / currentWidth;
    const Cell& boardCell = GetCell(state, x, y);
    for (const auto& object : boardCell.objects) {
        if (object.element == element) return true;
    }
    return false;
}

bool HasPreferredRuleLayout(const GameState& state, const RuleSearchContext& context) {
    const int roles[3] = {context.noun, TEXT_IS, context.prop};
    for (const auto& layout : context.layouts) {
        if (layout.recoveryPenalty != context.bestRecoveryPenalty) continue;
        bool complete = true;
        for (int role = 0; role < 3; ++role) {
            if (!HasElementAt(state, roles[role], layout.cells[role])) {
                complete = false;
                break;
            }
        }
        if (complete) return true;
    }
    return false;
}
