#include "placement_search.h"
#include "search_node.h"
#include "heuristics.h"
#include "../movement.h"
#include <algorithm>
#include <set>

struct PlacementTarget {
    int element;
    int cell;
};

struct PlacementSearchContext {
    std::vector<PlacementTarget> targets;
    std::vector<std::vector<int>> reverseDistances;
    std::vector<bool> routeCells;
};

static bool HasPlacementTargets(const GameState& state,
                                const PlacementSearchContext& context) {
    for (const auto& target : context.targets) {
        if (!HasElementAt(state, target.element, target.cell)) return false;
    }
    return true;
}

static int GetPlacementHeuristic(const GameState& state,
                                 const PlacementSearchContext& context) {
    const int unreachable = 1000000;
    struct Occurrence { int element; int cell; int id; };
    std::vector<Occurrence> occurrences;
    int id = 0;
    for (int y = 0; y < currentHeight; ++y) {
        for (int x = 0; x < currentWidth; ++x) {
            const Cell& cell = GetCell(state, x, y);
            for (const auto& object : cell.objects) {
                for (const auto& target : context.targets) {
                    if (object.element == target.element) {
                        occurrences.push_back({object.element, y * currentWidth + x, id++});
                        break;
                    }
                }
            }
        }
    }

    int best = unreachable;
    std::set<int> used;
    std::function<void(size_t, int)> assign = [&](size_t targetIndex, int cost) {
        if (cost >= best) return;
        if (targetIndex == context.targets.size()) {
            best = cost;
            return;
        }
        const PlacementTarget& target = context.targets[targetIndex];
        const auto& distances = context.reverseDistances[targetIndex];
        for (const auto& occurrence : occurrences) {
            if (occurrence.element != target.element || used.count(occurrence.id)) continue;
            int distance = distances[occurrence.cell];
            if (distance >= unreachable) continue;
            used.insert(occurrence.id);
            assign(targetIndex + 1, cost + distance);
            used.erase(occurrence.id);
        }
    };
    assign(0, 0);
    return best >= unreachable ? 1000 : best;
}

static PlacementSearchContext BuildPlacementSearchContext(
    const GameState& state,
    const std::vector<std::tuple<int, int, int>>& placements, const std::set<int>& reserved,
    const CollisionEvent* collision) {
    PlacementSearchContext context;
    std::vector<bool> blocked(currentWidth * currentHeight, false);
    for (int cell : reserved) blocked[cell] = true;
    for (int y = 0; y < currentHeight; ++y) {
        for (int x = 0; x < currentWidth; ++x) {
            const Cell& cell = GetCell(state, x, y);
            for (const auto& object : cell.objects) {
                if (HasProp(state, object.element, P_STOP) &&
                    !HasProp(state, object.element, P_PUSH)) {
                    blocked[y * currentWidth + x] = true;
                    break;
                }
            }
        }
    }

    // Only the selected lock may be entered through STOP. Replay below
    // checks the exact pair and location before accepting the transition.
    if (collision && collision->unlock) blocked[collision->cell] = false;
    for (const auto& placement : placements) {
        auto [element, x, y] = placement;
        // A shared anchor already in place needs no push.
        if (reserved.count(y * currentWidth + x) &&
            HasElementAt(state, element, y * currentWidth + x)) continue;
        context.targets.push_back({element, y * currentWidth + x});
        context.reverseDistances.push_back(
            BuildReversePushDistances(blocked, y * currentWidth + x));
    }
    context.routeCells.assign(currentWidth * currentHeight, false);

    // Mark only shortest reverse-push paths from matching word occurrences to
    // their exact target cells. This is substantially narrower than marking
    // every cell within the same distance radius.
    const int dx[] = {1, -1, 0, 0};
    const int dy[] = {0, 0, 1, -1};
    for (size_t targetIndex = 0; targetIndex < context.targets.size(); ++targetIndex) {
        const auto& target = context.targets[targetIndex];
        const auto& distances = context.reverseDistances[targetIndex];
        for (int y = 0; y < currentHeight; ++y) {
            for (int x = 0; x < currentWidth; ++x) {
                const Cell& cell = GetCell(state, x, y);
                bool matches = false;
                for (const auto& object : cell.objects) {
                    if (object.element == target.element) { matches = true; break; }
                }
                int source = y * currentWidth + x;
                if (!matches || distances[source] >= 1000000) continue;

                std::queue<int> route;
                std::vector<bool> seen(currentWidth * currentHeight, false);
                route.push(source);
                seen[source] = true;
                while (!route.empty()) {
                    int current = route.front();
                    route.pop();
                    context.routeCells[current] = true;
                    if (distances[current] == 0) continue;
                    int currentX = current % currentWidth;
                    int currentY = current / currentWidth;
                    for (int direction = 0; direction < 4; ++direction) {
                        int nextX = currentX + dx[direction];
                        int nextY = currentY + dy[direction];
                        if (nextX < 0 || nextX >= currentWidth ||
                            nextY < 0 || nextY >= currentHeight) continue;
                        int next = nextY * currentWidth + nextX;
                        if (!seen[next] && distances[next] == distances[current] - 1) {
                            seen[next] = true;
                            route.push(next);
                        }
                    }
                }
            }
        }
    }
    return context;
}

bool MatchesCollision(const CollisionEvent& wanted, const std::vector<CollisionEvent>& events) {
    for (const auto& e : events)
        if (e.cell == wanted.cell && e.unlock == wanted.unlock &&
            ((e.first == wanted.first && e.second == wanted.second) ||
             (e.second == wanted.first && e.first == wanted.second))) return true;
    return false;
}

std::string SolveExactPlacements(
    const GameState& startState,
    const std::vector<std::tuple<int, int, int>>& placements,
    const std::function<bool(const GameState&)>& goal,
    const CollisionEvent* collision,
    int maxIterations,
    const std::atomic<bool>* cancel,
    const SolverProgressCallback& progress,
    const std::string& attemptName, const std::set<int>& reserved) {
    PlacementSearchContext context = BuildPlacementSearchContext(startState, placements, reserved, collision);
    std::priority_queue<StateNode, std::vector<StateNode>, std::greater<StateNode>> pending;
    std::unordered_set<std::string> visited;
    int initialHeuristic = GetPlacementHeuristic(startState, context);
    if (initialHeuristic >= 1000) return "";
    pending.push({startState, nullptr, 0, initialHeuristic, 0, true});
    const int dx[] = {1, 0, -1, 0};
    const int dy[] = {0, 1, 0, -1};
    const char directionChar[] = {'R', 'D', 'L', 'U'};
    int iterations = 0;

    int iterationLimit = (std::min)(maxIterations, 5000);
    while (!pending.empty() && iterations < iterationLimit) {
        if (cancel && cancel->load()) return "Solver cancelled";
        StateNode current = pending.top();
        pending.pop();
        ++iterations;
        if (progress) {
            progress(current.state, {attemptName, "exact placement",
                     current.pushes, static_cast<size_t>(iterations), pending.size(),
                     visited.size(), current.heuristic});
        }
        if (!collision && HasPlacementTargets(current.state, context) &&
            goal(current.state)) {
            return BuildPath(current.path);
        }

        if (MultiplePlayers(current.state)) {
            if (!visited.insert(SerializeState(current.state)).second) continue;
            std::string hit;
            ExpandInputs(current, [&](GameState next, std::shared_ptr<PathLink> path, const auto& events) {
                for (int cell : reserved) {
                    for (const auto& obj : startState.grid[cell].objects)
                        if (obj.element >= TEXT_BABA && !HasElementAt(next, obj.element, cell)) return;
                }
                if (collision && MatchesCollision(*collision, events)) hit = BuildPath(path);
                int estimate = GetPlacementHeuristic(next, context);
                pending.push({std::move(next), path, current.pushes + 1, estimate, 0, true});
            });
            if (!hit.empty()) return hit;
            continue;
        }
        GameState canonical = current.state;
        CanonicalizeState(canonical);
        if (!visited.insert(SerializeState(canonical)).second) continue;
        auto player = FindPlayerPos(current.state);
        if (player.first < 0) continue;
        auto reachable = GetReachableCells(current.state, {player});

        for (int y = 0; y < currentHeight; ++y) {
            for (int x = 0; x < currentWidth; ++x) {
                if (!reachable[y * currentWidth + x]) continue;
                for (int direction = 0; direction < 4; ++direction) {
                    int targetX = x + dx[direction];
                    int targetY = y + dy[direction];
                    if (targetX < 0 || targetX >= currentWidth ||
                        targetY < 0 || targetY >= currentHeight) continue;
                    const Cell& targetCell = GetCell(current.state, targetX, targetY);
                    bool hasPush = false;
                    for (const auto& object : targetCell.objects) {
                        if (HasProp(current.state, object.element, P_PUSH)) {
                            hasPush = true;
                            break;
                        }
                    }
                    if (!hasPush || !CanMove(current.state, x, y,
                                              dx[direction], dy[direction])) continue;

                    bool relevant = false;
                    bool pushedTargetWord = false;
                    bool obstructsSlot = false;
                    int chainLength = 0;
                    bool deadlock = false;
                    int chainX = targetX;
                    int chainY = targetY;
                    while (chainX >= 0 && chainX < currentWidth &&
                           chainY >= 0 && chainY < currentHeight) {
                        const Cell& chain = GetCell(current.state, chainX, chainY);
                        bool chainPush = false;
                        for (const auto& object : chain.objects) {
                            if (!HasProp(current.state, object.element, P_PUSH)) continue;
                            chainPush = true;
                            int source = chainY * currentWidth + chainX;
                            if (reserved.count(source)) { deadlock = true; break; }
                            int destinationX = chainX + dx[direction];
                            int destinationY = chainY + dy[direction];
                            if (destinationX < 0 || destinationX >= currentWidth ||
                                destinationY < 0 || destinationY >= currentHeight) continue;
                            int destination = destinationY * currentWidth + destinationX;
                            bool targetWord = false;
                            bool targetDestination = false;
                            for (const auto& target : context.targets) {
                                if (destination == target.cell && object.element != target.element)
                                    obstructsSlot = true;
                                if (object.element == target.element) {
                                    targetWord = true;
                                    if (destination == target.cell) targetDestination = true;
                                }
                            }
                            pushedTargetWord = pushedTargetWord || targetWord;
                            relevant = relevant || targetWord || context.routeCells[source] ||
                                       context.routeCells[destination];
                            if (targetWord && IsBoardCorner(destinationX, destinationY) &&
                                !targetDestination) deadlock = true;
                        }
                        if (!chainPush || deadlock) break;
                        ++chainLength;
                        chainX += dx[direction];
                        chainY += dy[direction];
                    }
                    if (deadlock || !relevant) continue;

                    std::string walk = GetWalkPath(current.state, player.first, player.second, x, y);
                    if (walk.empty() && (player.first != x || player.second != y)) continue;
                    GameState next = current.state;
                    TeleportPlayer(next, player.first, player.second, x, y);
                    std::vector<CollisionEvent> events;
                    next = MakeMove(next, dx[direction], dy[direction], collision ? &events : nullptr);
                    if (FindPlayerPos(next).first < 0) continue;
                    auto nextPath = std::make_shared<PathLink>(
                        PathLink{current.path, walk + directionChar[direction],
                                 targetY * currentWidth + targetX,
                                 dy[direction] * currentWidth + dx[direction], chainLength});
                    if (collision ? MatchesCollision(*collision, events) :
                                    HasPlacementTargets(next, context) && goal(next)) {
                        return BuildPath(nextPath);
                    }
                    int heuristic = GetPlacementHeuristic(next, context);
                    int cost = current.detourCost + nextPath->ReversalCost();
                    // Leave staging space clear for words still to be placed.
                    int priority = (pushedTargetWord ? 0 : 1) + (obstructsSlot ? 2 : 0);
                    pending.push({std::move(next), std::move(nextPath), current.pushes + 1,
                                  heuristic, priority, true, cost});
                }
            }
        }
    }
    return "";
}
