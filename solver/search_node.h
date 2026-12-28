#pragma once
#include "pathfinding.h"
#include <memory>

struct PathLink {
    std::shared_ptr<const PathLink> parent;
    std::string segment;
    int pushSource = -1;
    int pushStep = 0;
    int chainLength = 0;

    // Follow a word across intervening pushes of other words. A reversal
    // can be necessary, so only change its priority.
    int ReversalCost() const {
        auto previous = parent.get();
        for (int i = 0; previous && i < 24; ++i, previous = previous->parent.get()) {
            if (!previous->chainLength) break;
            int offset = pushSource - previous->pushSource;
            if (offset % previous->pushStep != 0) continue;
            int index = offset / previous->pushStep;
            if (index > 0 && index <= previous->chainLength)
                return previous->pushStep == -pushStep ? 2 : 0;
        }
        return 0;
    }
};

struct StateNode {
    GameState state;
    std::shared_ptr<const PathLink> path;
    int pushes;
    int heuristic; // A* Cost
    int focusPenalty;
    bool ruleSearch;
    int detourCost = 0;

    // Rule construction is optimized for discovery time rather than proving
    // the shortest solution. Weighted best-first strongly favors progress
    // toward a recoverable layout while still suppressing long detours.
    bool operator>(const StateNode& other) const {
        if (ruleSearch) {
            int score = pushes + 3 * heuristic + detourCost;
            int otherScore = other.pushes + 3 * other.heuristic + other.detourCost;
            if (score != otherScore) return score > otherScore;
            if (focusPenalty != other.focusPenalty) return focusPenalty > other.focusPenalty;
            if (pushes != other.pushes) return pushes > other.pushes;
            return false;
        }
        // Prioritize Pushes FIRST, then Heuristic (Distance) as tie-breaker.
        if (pushes != other.pushes) return pushes > other.pushes;
        return heuristic > other.heuristic;
    }
};

template<class Emit>
void ExpandInputs(const StateNode& node, Emit emit) {
    const int dx[] = {1,0,-1,0}, dy[] = {0,1,0,-1};
    for (int i=0; i<4; ++i) {
        std::vector<CollisionEvent> events;
        GameState next = MakeMove(node.state, dx[i], dy[i], &events);
        if (FindPlayerPos(next).first < 0) continue;
        emit(std::move(next), std::make_shared<PathLink>(PathLink{node.path, std::string(1,"RDLU"[i])}), events);
    }
}

std::string BuildPath(const std::shared_ptr<const PathLink>& end);
bool MultiplePlayers(const GameState& state);
