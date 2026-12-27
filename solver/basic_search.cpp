#include "../solver.h"
#include <tuple>
#include <iostream>

std::string Solve(const GameState& startState, const std::atomic<bool>* cancel,
                  const SolverProgressCallback& progress) {
    std::queue<std::tuple<GameState, std::string, int>> q;
    std::unordered_set<std::string> visited;

    std::string initialHash = SerializeState(startState);

    q.push(std::make_tuple(startState, "", 0));
    visited.insert(initialHash);

    // Prioritize directions? usually R/D are more common openers, but standard is fine
    std::vector<std::tuple<int, int, char>> dirs = {
        {1, 0, 'R'}, {0, 1, 'D'}, {-1, 0, 'L'}, {0, -1, 'U'}
    };

    int currentDepth = 0;
    long long visitedCount = 1;
    size_t processedCount = 0;

    while(!q.empty()) {
        if (cancel && cancel->load()) return "Solver cancelled";
        auto& front = q.front();
        GameState& state = std::get<0>(front);
        std::string path = std::get<1>(front);
        int depth = std::get<2>(front);
        ++processedCount;

        if (progress) {
            progress(state, {"WIN", "basic search", depth, processedCount,
                             q.size(), static_cast<size_t>(visitedCount), -1});
        }

        // Check for win BEFORE generating children
        // (This saves 1 cycle of expansion)
        if(state.hasWon) return path;

        // Logging
        if(depth > currentDepth) {
            currentDepth = depth;
            std::cout << "Depth: " << currentDepth
                      << " | Queue: " << q.size()
                      << " | Unique States: " << visitedCount << std::endl;
        }

        // Generate Moves
        for(auto& dir : dirs) {
            int dx = std::get<0>(dir);
            int dy = std::get<1>(dir);
            char c = std::get<2>(dir);

            // Generate new state
            GameState newState = MakeMove(state, dx, dy);

            std::string ser = SerializeState(newState);

            if(visited.find(ser) == visited.end()) {
                visited.insert(ser);
                visitedCount++;
                q.push(std::make_tuple(std::move(newState), path + c, depth + 1));
            }
        }
        q.pop();
    }
    return "No solution found";
}
