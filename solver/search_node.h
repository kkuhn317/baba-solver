#pragma once
#include "pathfinding.h"
#include <memory>

struct PathLink {
    std::shared_ptr<const PathLink> parent;
    std::string segment;
};

struct StateNode {
    GameState state;
    std::shared_ptr<const PathLink> path;
    int pushes;
    int heuristic; // A* Cost
    int focusPenalty;
    bool ruleSearch;

    // Rule construction is optimized for discovery time rather than proving
    // the shortest solution. Weighted best-first strongly favors progress
    // toward a recoverable layout while still suppressing long detours.
    bool operator>(const StateNode& other) const {
        if (ruleSearch) {
            int score = pushes + 3 * heuristic;
            int otherScore = other.pushes + 3 * other.heuristic;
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
        std::vector<SinkEvent> events;
        GameState next = MakeMove(node.state, dx[i], dy[i], &events);
        if (FindPlayerPos(next).first < 0) continue;
        emit(std::move(next), std::make_shared<PathLink>(PathLink{node.path, std::string(1,"RDLU"[i])}), events);
    }
}

std::string BuildPath(const std::shared_ptr<const PathLink>& end);
bool MultiplePlayers(const GameState& state);
