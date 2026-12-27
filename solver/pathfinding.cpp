#include "pathfinding.h"
#include <queue>
#include <set>

// Checks if a cell is safe to walk on (not blocked, not a hazard)
static bool IsWalkable(const GameState& state, int x, int y, bool isMelt) {
    const GameState& s = state;
    const Cell& c = GetCell(s, x, y);
    for(const auto& obj : c.objects) {
        if(HasProp(s, obj.element, P_STOP) ||
           HasProp(s, obj.element, P_PUSH) ||
           HasProp(s, obj.element, P_SINK) ||
           HasProp(s, obj.element, P_DEFEAT)) {
            return false;
        }
        if (isMelt && HasProp(s, obj.element, P_HOT)) {
            return false;
        }
    }
    return true;
}

// Returns a boolean mask of all cells reachable by walking from (sx, sy)
std::vector<bool> GetReachableCells(const GameState& state, const std::vector<std::pair<int, int>>& starts) {
    std::vector<bool> visited(currentWidth * currentHeight, false);
    std::queue<std::pair<int,int>> q;

    bool isMelt = false;
    for(int i=0; i<100; i++) {
        if ((state.propertyMap[i] & P_YOU) && (state.propertyMap[i] & P_MELT)) {
            isMelt = true;
            break;
        }
    }

    for(const auto& p : starts) {
        if (p.first >= 0 && p.second >= 0 && !visited[p.second * currentWidth + p.first]) {
            visited[p.second * currentWidth + p.first] = true;
            q.push(p);
        }
    }
    if (q.empty()) return visited;

    int dx[] = {1, -1, 0, 0};
    int dy[] = {0, 0, 1, -1};

    while(!q.empty()) {
        auto [cx, cy] = q.front(); q.pop();

        for(int i=0; i<4; i++) {
            int nx = cx + dx[i], ny = cy + dy[i];
            if(nx >= 0 && nx < currentWidth && ny >= 0 && ny < currentHeight) {
                if(!visited[ny * currentWidth + nx] && IsWalkable(state, nx, ny, isMelt)) {
                    visited[ny * currentWidth + nx] = true;
                    q.push({nx, ny});
                }
            }
        }
    }
    return visited;
}

// Returns a boolean mask of cells that are reachable OR adjacent to reachable cells
std::vector<bool> GetAccessibleCells(const std::vector<bool>& reachable) {
    std::vector<bool> accessible = reachable;
    int dx[] = {1, -1, 0, 0};
    int dy[] = {0, 0, 1, -1};

    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            if (reachable[y*currentWidth+x]) {
                for(int i=0; i<4; i++) {
                    int nx = x + dx[i], ny = y + dy[i];
                    if(nx >= 0 && nx < currentWidth && ny >= 0 && ny < currentHeight) {
                        accessible[ny*currentWidth+nx] = true;
                    }
                }
            }
        }
    }
    return accessible;
}

// Helper: Find player position (assumes single YOU)
std::pair<int, int> FindPlayerPos(const GameState& state) {
    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            const Cell& c = GetCell(state, x, y);
            for(const auto& obj : c.objects) {
                if(HasProp(state, obj.element, P_YOU)) return {x, y};
            }
        }
    }
    return {-1, -1};
}

// Helper: Find all player positions
std::vector<std::pair<int, int>> FindAllPlayerPos(const GameState& state) {
    std::vector<std::pair<int, int>> players;
    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            const Cell& c = GetCell(state, x, y);
            for(const auto& obj : c.objects) {
                if(HasProp(state, obj.element, P_YOU)) {
                    players.push_back({x, y});
                    break;
                }
            }
        }
    }
    return players;
}

// Helper: BFS for pathfinding (walking only)
std::string GetWalkPath(const GameState& state, int sx, int sy, int ex, int ey) {
    if (sx == ex && sy == ey) return "";

    bool isMelt = false;
    for(int i=0; i<100; i++) {
        if ((state.propertyMap[i] & P_YOU) && (state.propertyMap[i] & P_MELT)) {
            isMelt = true;
            break;
        }
    }

    struct Node { int x, y; std::string path; };
    std::queue<Node> q;
    q.push({sx, sy, ""});
    std::vector<bool> visited(currentWidth * currentHeight, false);
    visited[sy * currentWidth + sx] = true;

    int dx[] = {1, -1, 0, 0};
    int dy[] = {0, 0, 1, -1};
    char dc[] = {'R', 'L', 'D', 'U'};

    while(!q.empty()) {
        Node curr = q.front(); q.pop();
        if (curr.x == ex && curr.y == ey) return curr.path;

        for(int i=0; i<4; i++) {
            int nx = curr.x + dx[i], ny = curr.y + dy[i];
            if(nx >= 0 && nx < currentWidth && ny >= 0 && ny < currentHeight) {
                if(!visited[ny * currentWidth + nx]) {
                    if(IsWalkable(state, nx, ny, isMelt)) {
                        visited[ny * currentWidth + nx] = true;
                        q.push({nx, ny, curr.path + dc[i]});
                    }
                }
            }
        }
    }
    return "";
}

void TeleportPlayer(GameState& state, int sx, int sy, int ex, int ey) {
    if (sx == ex && sy == ey) return;
    Cell& src = GetCell(state, sx, sy);
    Cell& dst = GetCell(state, ex, ey);
    for(auto it = src.objects.begin(); it != src.objects.end(); ) {
        if(HasProp(state, it->element, P_YOU)) {
            dst.objects.push_back(*it);
            it = src.objects.erase(it);
            break;
        } else { ++it; }
    }
}

void CanonicalizeState(GameState& state) {
    std::pair<int, int> p = FindPlayerPos(state);
    int px = p.first; int py = p.second;
    if (px == -1) return;

    auto reachable = GetReachableCells(state, {{px, py}});

    // Find top-left most reachable cell (Row-major scan finds min Y then min X)
    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            if(reachable[y*currentWidth+x]) {
                TeleportPlayer(state, px, py, x, y);
                return;
            }
        }
    }
}

// --- REACHABILITY HELPERS ---

// Returns a boolean mask of cells where the block at (bx, by) can be pushed to.
std::vector<bool> GetPushableReach(const GameState& state, int bx, int by) {
    std::vector<bool> result(currentWidth * currentHeight, false);

    // 1. Check if object is pushable
    bool isPush = false;
    const Cell& c = GetCell(state, bx, by);
    for(const auto& o : c.objects) if(HasProp(state, o.element, P_PUSH)) isPush = true;
    if(!isPush) return result;

    // 2. Find Players
    auto players = FindAllPlayerPos(state);
    if(players.empty()) return result;

    // 3. BFS
    // State: BoxPos (int), CanonicalPlayerPos (int)
    std::set<std::pair<int, int>> visited;
    struct Node { int bx, by; int px, py; };
    std::queue<Node> q;

    // Initial Reachability
    std::vector<bool> initialReachable = GetReachableCells(state, players);

    // Find canonical player pos (first reachable cell)
    int initialCanP = -1;
    for(int i=0; i<currentWidth*currentHeight; i++) {
        if(initialReachable[i]) { initialCanP = i; break; }
    }
    if(initialCanP == -1) return result;

    result[by * currentWidth + bx] = true;

    int pX = initialCanP % currentWidth;
    int pY = initialCanP / currentWidth;

    q.push({bx, by, pX, pY});
    visited.insert({by * currentWidth + bx, initialCanP});

    int dx[] = {1, -1, 0, 0};
    int dy[] = {0, 0, 1, -1};

    bool isMelt = false;
    for(int i=0; i<100; i++) if ((state.propertyMap[i] & P_YOU) && (state.propertyMap[i] & P_MELT)) isMelt = true;

    while(!q.empty()) {
        Node curr = q.front(); q.pop();

        // Compute reachable area for player with box at curr.bx, curr.by
        std::vector<bool> pReachable(currentWidth * currentHeight, false);
        std::queue<std::pair<int,int>> pq;

        if (curr.px >= 0 && curr.px < currentWidth && curr.py >= 0 && curr.py < currentHeight) {
            pq.push({curr.px, curr.py});
            pReachable[curr.py * currentWidth + curr.px] = true;
        }

        while(!pq.empty()) {
            auto [cx, cy] = pq.front(); pq.pop();
            for(int i=0; i<4; i++) {
                int nx = cx + dx[i], ny = cy + dy[i];
                if(nx >= 0 && nx < currentWidth && ny >= 0 && ny < currentHeight) {
                    if(!pReachable[ny * currentWidth + nx]) {
                        if(nx == curr.bx && ny == curr.by) continue; // Blocked by current box

                        bool walkable = true;
                        if (nx == bx && ny == by) {
                            // Original box position: check if OTHER objects block
                            const Cell& cell = GetCell(state, nx, ny);
                            for(const auto& obj : cell.objects) {
                                if(HasProp(state, obj.element, P_PUSH)) continue;
                                if(HasProp(state, obj.element, P_STOP) ||
                                   HasProp(state, obj.element, P_SINK) ||
                                   HasProp(state, obj.element, P_DEFEAT)) {
                                    walkable = false; break;
                                }
                                if (isMelt && HasProp(state, obj.element, P_HOT)) { walkable = false; break; }
                            }
                        } else {
                            walkable = IsWalkable(state, nx, ny, isMelt);
                        }

                        if(walkable) {
                            pReachable[ny * currentWidth + nx] = true;
                            pq.push({nx, ny});
                        }
                    }
                }
            }
        }

        // Try Pushing
        for(int i=0; i<4; i++) {
            int pushX = curr.bx - dx[i];
            int pushY = curr.by - dy[i];

            if(pushX >= 0 && pushX < currentWidth && pushY >= 0 && pushY < currentHeight && pReachable[pushY * currentWidth + pushX]) {
                int destX = curr.bx + dx[i];
                int destY = curr.by + dy[i];

                if(destX >= 0 && destX < currentWidth && destY >= 0 && destY < currentHeight) {
                    bool destValid = true;
                    bool isSink = false;

                    const Cell& destCell = GetCell(state, destX, destY);
                    for(const auto& obj : destCell.objects) {
                        if (destX == bx && destY == by) {
                            if(HasProp(state, obj.element, P_PUSH)) continue;
                        }
                        if(HasProp(state, obj.element, P_STOP)) { destValid = false; break; }
                        if(HasProp(state, obj.element, P_SINK)) { isSink = true; }
                    }

                    if(destValid) {
                        if (isSink) {
                            result[destY * currentWidth + destX] = true;
                        } else {
                            // Calculate canonical player pos for new state
                            int minIdx = 100000;
                            std::queue<std::pair<int,int>> cpq;
                            std::vector<bool> cVis(currentWidth * currentHeight, false);
                            cpq.push({curr.bx, curr.by}); // Player moves to where box was
                            cVis[curr.by * currentWidth + curr.bx] = true;

                            while(!cpq.empty()) {
                                auto [cx, cy] = cpq.front(); cpq.pop();
                                int idx = cy * currentWidth + cx;
                                if (idx < minIdx) minIdx = idx;

                                for(int k=0; k<4; k++) {
                                    int nx = cx + dx[k], ny = cy + dy[k];
                                    if(nx >= 0 && nx < currentWidth && ny >= 0 && ny < currentHeight) {
                                        if(!cVis[ny*currentWidth+nx]) {
                                            if(nx == destX && ny == destY) continue;

                                            bool w = true;
                                            if(nx == bx && ny == by) {
                                                 const Cell& cell = GetCell(state, nx, ny);
                                                 for(const auto& obj : cell.objects) {
                                                     if(HasProp(state, obj.element, P_PUSH)) continue;
                                                     if(HasProp(state, obj.element, P_STOP) ||
                                                        HasProp(state, obj.element, P_SINK) ||
                                                        HasProp(state, obj.element, P_DEFEAT)) {
                                                         w = false; break;
                                                     }
                                                     if (isMelt && HasProp(state, obj.element, P_HOT)) { w = false; break; }
                                                 }
                                            } else {
                                                w = IsWalkable(state, nx, ny, isMelt);
                                            }

                                            if(w) {
                                                cVis[ny*currentWidth+nx] = true;
                                                cpq.push({nx, ny});
                                            }
                                        }
                                    }
                                }
                            }

                            if(visited.find({destY * currentWidth + destX, minIdx}) == visited.end()) {
                                visited.insert({destY * currentWidth + destX, minIdx});
                                result[destY * currentWidth + destX] = true;
                                q.push({destX, destY, curr.bx, curr.by});
                            }
                        }
                    }
                }
            }
        }
    }
    return result;
}
