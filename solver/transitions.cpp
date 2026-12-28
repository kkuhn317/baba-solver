#include "transitions.h"
#include "placement_search.h"
#include <algorithm>
#include <queue>

std::string GetLogicHash(const GameState& s) {
    std::string hash = "";
    for(int i=0; i<TEXT_BABA; i++) if(s.propertyMap[i]) hash += std::to_string(i) + ":" + std::to_string(s.propertyMap[i]) + "|";
    hash += "_TXT_";
    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            const Cell& c = GetCell(s, x, y);
            for(const auto& o : c.objects) hash += std::to_string(o.element) + "@" + std::to_string(y*currentWidth+x) + ",";
        }
    }
    return hash;
}

// The fast "Reach WIN" transition is deliberately walking-only: it rejects
// every move that changes a non-YOU object.  Starting that search is therefore
// pointless unless at least one physical WIN object can be entered without
// pushing it and without being stopped by it.
static bool HasWalkableWinTarget(const GameState& state) {
    for (const Cell& cell : state.grid) {
        for (const Object& object : cell.objects) {
            if (HasProp(state, object.element, P_WIN) &&
                !HasProp(state, object.element, P_PUSH) &&
                !HasProp(state, object.element, P_STOP)) {
                return true;
            }
        }
    }
    return false;
}

// Search only through real game transitions. High-level logic is allowed to
// propose a goal, but it never gets to manufacture the successor state.
ConcreteTransition FindConcreteTransition(
    const GameState& start,
    const std::function<bool(const GameState&)>& isGoal,
    int maxDepth,
    int maxStates,
    const std::function<bool(const GameState&, const GameState&)>& allowTransition,
    const std::atomic<bool>* cancel,
    const SolverProgressCallback& progress,
    const std::string& progressTarget) {
    struct Node {
        GameState state;
        std::string moves;
        int depth;
    };

    GameState initial = start;
    ParseRules(initial);
    CheckWin(initial);
    if (isGoal(initial)) return {true, initial, ""};

    std::queue<Node> search;
    std::unordered_set<std::string> seen;
    seen.insert(SerializeState(initial));
    search.push({initial, "", 0});

    const int dx[] = {1, 0, -1, 0};
    const int dy[] = {0, 1, 0, -1};
    const char dc[] = {'R', 'D', 'L', 'U'};

    while (!search.empty() && static_cast<int>(seen.size()) < maxStates) {
        if (cancel && cancel->load()) return {};
        Node current = std::move(search.front());
        search.pop();
        if (progress) {
            progress(current.state, {progressTarget, "legal moves", current.depth,
                                     seen.size(), search.size(), seen.size(), -1});
        }
        if (current.depth >= maxDepth) continue;

        for (int i = 0; i < 4; ++i) {
            GameState next = MakeMove(current.state, dx[i], dy[i]);
            if (allowTransition && !allowTransition(current.state, next)) continue;

            std::string hash = SerializeState(next);
            if (!seen.insert(hash).second) continue;

            std::string moves = current.moves + dc[i];
            if (isGoal(next)) return {true, std::move(next), std::move(moves)};
            search.push({std::move(next), std::move(moves), current.depth + 1});
        }
    }
    return {};
}

static std::string SerializeNonYouObjects(const GameState& source) {
    GameState state = source;
    for (auto& cell : state.grid) {
        cell.objects.erase(
            std::remove_if(cell.objects.begin(), cell.objects.end(), [&](const Object& object) {
                return HasProp(state, object.element, P_YOU);
            }),
            cell.objects.end());
    }
    return SerializeState(state);
}

bool ReplayConcreteMoves(const GameState& start, const std::string& moves, GameState& result,
                                const CollisionEvent* collision) {
    result = start;
    std::vector<CollisionEvent> events;
    for (char move : moves) {
        int dx = 0;
        int dy = 0;
        if (move == 'R') dx = 1;
        else if (move == 'D') dy = 1;
        else if (move == 'L') dx = -1;
        else if (move == 'U') dy = -1;
        else return false;
        events.clear();
        result = MakeMove(result, dx, dy, collision ? &events : nullptr);
    }
    return !collision || MatchesCollision(*collision, events);
}

ConcreteTransition WalkToWin(const GameState& state, const std::atomic<bool>* cancel,
                                    const SolverProgressCallback& progress) {
    if (state.hasWon) return {true, state, ""};
    if (!HasWalkableWinTarget(state)) return {};
    return FindConcreteTransition(state,
        [](const GameState& candidate) { return candidate.hasWon; },
        currentWidth * currentHeight, 20000,
        [](const GameState& before, const GameState& after) {
            return SerializeNonYouObjects(before) == SerializeNonYouObjects(after);
        }, cancel, progress, "Reach WIN");
}
