#include "search_node.h"
#include "../solver.h"
#include "heuristics.h"
#include "../movement.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <mutex>
#include <unordered_map>

std::string BuildPath(const std::shared_ptr<const PathLink>& end) {
    std::vector<std::string> segments;
    size_t totalLength = 0;
    for (auto link = end; link; link = link->parent) {
        totalLength += link->segment.size();
        segments.push_back(link->segment);
    }
    std::string result;
    result.reserve(totalLength);
    for (auto it = segments.rbegin(); it != segments.rend(); ++it) result += *it;
    return result;
}

static std::mutex ruleCacheMutex;
static std::unordered_map<std::string, std::string> ruleSolutionCache;
static std::unordered_set<std::string> failedRuleCache;

static std::string MakeRuleCacheKey(const GameState& source, int noun, int prop) {
    return std::to_string(currentWidth) + "x" + std::to_string(currentHeight) + ":" +
           std::to_string(noun) + ":" + std::to_string(prop) + ":" + SerializeState(source);
}

// Walking to a push position can move every other YOU. Keep the full board
// as the visited key and expand individual inputs until only one YOU remains.
bool MultiplePlayers(const GameState& state) {
    int count = 0;
    for (const auto& cell : state.grid)
        for (const auto& o : cell.objects)
            if ((state.propertyMap[o.element] & P_YOU) && ++count > 1) return true;
    return false;
}

std::string SolveOptimized(const GameState& startState, int targetNoun, int targetProp,
                           int maxIterations, const std::atomic<bool>* cancel,
                           const SolverProgressCallback& progress) {
    std::priority_queue<StateNode, std::vector<StateNode>, std::greater<StateNode>> pq;
    std::unordered_set<std::string> visited;
    bool solvingForRule = (targetNoun != -1);

    std::string cacheKey;
    if (solvingForRule) {
        cacheKey = MakeRuleCacheKey(startState, targetNoun, targetProp);
        std::lock_guard<std::mutex> lock(ruleCacheMutex);
        auto cached = ruleSolutionCache.find(cacheKey);
        if (cached != ruleSolutionCache.end()) {
            std::cout << "  [Push Search] Cache hit for " << GetElementName(targetNoun)
                      << " IS " << GetElementName(targetProp) << std::endl;
            return cached->second;
        }
        if (failedRuleCache.find(cacheKey) != failedRuleCache.end()) {
            std::cout << "  [Push Search] Cached impossible rule: " << GetElementName(targetNoun)
                      << " IS " << GetElementName(targetProp) << std::endl;
            return "";
        }
    }

    std::unique_ptr<RuleSearchContext> ruleContext;
    if (solvingForRule) {
        ruleContext = std::make_unique<RuleSearchContext>(
            BuildRuleSearchContext(startState, targetNoun, targetProp));
    }

    int h = GetHeuristic(startState, ruleContext.get());
    if (solvingForRule && h >= 1000) {
        std::lock_guard<std::mutex> lock(ruleCacheMutex);
        failedRuleCache.insert(cacheKey);
        std::cout << "  [Push Search] No feasible placement for "
                  << GetElementName(targetNoun) << " IS " << GetElementName(targetProp)
                  << std::endl;
        return "";
    }
    pq.push({startState, nullptr, 0, h, 0, solvingForRule});

    int dxs[] = {1, 0, -1, 0};
    int dys[] = {0, 1, 0, -1};
    char dcs[] = {'R', 'D', 'L', 'U'};

    int iterations = 0;
    int totalIterations = 0;
    int maxPushesLogged = -1;
    bool relevantOnly = solvingForRule;
    bool provenImpossible = false;
    auto searchStarted = std::chrono::steady_clock::now();

    while(true) {
        if (cancel && cancel->load()) return "Solver cancelled";

        int phaseLimit = relevantOnly ? (std::max)(5000, maxIterations / 3) : maxIterations;
        if (pq.empty() || iterations >= phaseLimit) {
            if (relevantOnly) {
                std::cout << "  [Push Search] Focused routes exhausted; trying unrestricted pushes"
                          << std::endl;
                relevantOnly = false;
                iterations = 0;
                maxPushesLogged = -1;
                visited.clear();
                pq = {};
                pq.push({startState, nullptr, 0, h, 0, solvingForRule});
                continue;
            }
            provenImpossible = pq.empty();
            break;
        }

        iterations++;
        totalIterations++;

        StateNode current = pq.top(); pq.pop();
        GameState state = current.state;

        if (progress) {
            std::string targetName = solvingForRule
                ? GetElementName(targetNoun) + " IS " + GetElementName(targetProp)
                : "WIN";
            progress(state, {"Trying: " + targetName,
                             relevantOnly ? "focused pushes" : "push search",
                             current.pushes, static_cast<size_t>(totalIterations), pq.size(),
                             visited.size(), current.heuristic});
        }

        if (current.pushes > maxPushesLogged) {
            maxPushesLogged = current.pushes;
            std::cout << "Pushes: " << maxPushesLogged
                      << " | Queue: " << pq.size()
                      << " | Visited: " << visited.size() << std::endl;
        }

        if (totalIterations % 5000 == 0) {
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - searchStarted).count();
            std::string targetName = solvingForRule
                ? GetElementName(targetNoun) + " IS " + GetElementName(targetProp)
                : "WIN";
            std::cout << "  [Push Search] Target: " << targetName
                      << " | Processed: " << totalIterations
                      << " | Phase: " << (relevantOnly ? "focused" : "fallback")
                      << " | Queue: " << pq.size()
                      << " | Unique: " << visited.size()
                      << " | Best h: " << current.heuristic
                      << " | Time: " << elapsed << "ms" << std::endl;
        }

        // CHECK GOAL
        if (solvingForRule) {
            if ((state.propertyMap[TextToElement(targetNoun)] & TextToProp(targetProp)) != 0) {
                std::string path = BuildPath(current.path);
                // Recoverability guides which formation is explored first, but
                // it is not a requirement. Once the rule exists, let the logic
                // planner try using it instead of rearranging the text again.
                std::lock_guard<std::mutex> lock(ruleCacheMutex);
                ruleSolutionCache[cacheKey] = path;
                return path;
            }
        } else {
            if (state.hasWon) return BuildPath(current.path);
        }

        if (MultiplePlayers(state)) {
            if (!visited.insert(SerializeState(state)).second) continue;
            ExpandInputs(current, [&](GameState next, std::shared_ptr<PathLink> path, const auto&) {
                int estimate = GetHeuristic(next, ruleContext.get());
                pq.push({std::move(next), path, current.pushes + 1, estimate, 0, solvingForRule});
            });
            continue;
        }
        // Canonicalize
        GameState canon = state;
        CanonicalizeState(canon);
        std::string hash = SerializeState(canon);
        if (visited.find(hash) != visited.end()) continue;
        visited.insert(hash);

        std::pair<int, int> p = FindPlayerPos(state);
        int px = p.first; int py = p.second;
        if (px == -1) continue;

        auto reachable = GetReachableCells(state, {{px, py}});
        std::vector<std::pair<int,int>> pushableSources;

        for(int y=0; y<currentHeight; y++) {
            for(int x=0; x<currentWidth; x++) {
                if(reachable[y*currentWidth+x]) {
                    // Check WIN
                    if (!solvingForRule) {
                        const Cell& c = GetCell(state, x, y);
                        for(const auto& obj : c.objects) {
                            if(HasProp(state, obj.element, P_WIN)) {
                                return BuildPath(current.path) + GetWalkPath(state, px, py, x, y);
                            }
                        }
                    }
                    pushableSources.push_back({x, y});
                }
            }
        }

        // GENERATE PUSH MOVES
        for(auto& pos : pushableSources) {
            int rx = pos.first; int ry = pos.second;
            for(int i=0; i<4; i++) {
                int dx = dxs[i], dy = dys[i];
                int tx = rx + dx, ty = ry + dy;
                if(tx < 0 || tx >= currentWidth || ty < 0 || ty >= currentHeight) continue;

                bool isPush = false;
                const Cell& target = GetCell(state, tx, ty);
                for(const auto& obj : target.objects) {
                    if(HasProp(state, obj.element, P_PUSH)) { isPush = true; break; }
                }

                if(isPush && CanMove(state, rx, ry, dx, dy)) {
                    bool pushedFocusedWord = false;
                    int length = 0;
                    bool relevantPush = false;
                    if (solvingForRule) {
                        bool deadlock = false;
                        int chainX = tx, chainY = ty;
                        while (chainX >= 0 && chainX < currentWidth && chainY >= 0 && chainY < currentHeight) {
                            const Cell& chainCell = GetCell(state, chainX, chainY);
                            bool hasPush = false;
                            for (const auto& object : chainCell.objects) {
                                if (!HasProp(state, object.element, P_PUSH)) continue;
                                hasPush = true;
                                if (object.element == ruleContext->constrainedElement) pushedFocusedWord = true;
                                int destinationX = chainX + dx;
                                int destinationY = chainY + dy;
                                if (destinationX < 0 || destinationX >= currentWidth ||
                                    destinationY < 0 || destinationY >= currentHeight) continue;
                                int sourceCell = chainY * currentWidth + chainX;
                                int destinationCell = destinationY * currentWidth + destinationX;
                                if (object.element == targetNoun || object.element == TEXT_IS || object.element == targetProp ||
                                    ruleContext->routeCells[sourceCell] || ruleContext->routeCells[destinationCell]) {
                                    relevantPush = true;
                                }
                                if ((object.element == targetNoun || object.element == TEXT_IS || object.element == targetProp) &&
                                    IsBoardCorner(destinationX, destinationY) &&
                                    !IsGoalCellForElement(*ruleContext, object.element,
                                                          destinationCell)) {
                                    deadlock = true;
                                }
                            }
                            if (!hasPush || deadlock) break;
                            ++length;
                            chainX += dx;
                            chainY += dy;
                        }
                        if (deadlock) continue;
                        if (relevantOnly && !relevantPush) continue;
                    }

                    GameState nextState = state;
                    TeleportPlayer(nextState, px, py, rx, ry);
                    nextState = MakeMove(nextState, dx, dy);

                    if (FindPlayerPos(nextState).first == -1) continue;

                    // 2. Calculate New Heuristic for Child Node
                    int newH = GetHeuristic(nextState, ruleContext.get());
                    std::string walk = GetWalkPath(state, px, py, rx, ry);
                    if (walk.empty() && (px != rx || py != ry)) continue;

                    auto nextPath = std::make_shared<PathLink>(PathLink{
                        current.path, walk + dcs[i], ty * currentWidth + tx, dy * currentWidth + dx, length});
                    int cost = current.detourCost + (solvingForRule ? nextPath->ReversalCost() : 0);
                    int focusPenalty = solvingForRule && !pushedFocusedWord ? 1 : 0;
                    pq.push({nextState, std::move(nextPath), current.pushes + 1, newH,
                             focusPenalty, solvingForRule, cost});
                }
            }
        }
    }

    if (solvingForRule && provenImpossible && !(cancel && cancel->load())) {
        std::lock_guard<std::mutex> lock(ruleCacheMutex);
        failedRuleCache.insert(cacheKey);
    }
    return "";
}
