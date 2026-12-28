#include "expansion.h"
#include "pathfinding.h"
#include <algorithm>

bool LogicSolver::Expansion::TryCrossRules(bool priorityOnly) {
    // STRATEGY 3: Form Cross-Rule (Intersecting Rules)
    // Reuse an existing text object on the board as part of a new rule
    // When the last key is gone, replace its shared noun to give an
    // available object both PUSH and the missing unlocking property.
    if (priorityOnly) {
        // Extend a YOU sentence toward an object on the winning side
        // of a barrier, even when the original sentence is immovable.
        for (const auto& r : currentLocs) {
            if (r.prop != TEXT_YOU || !accessible[r.y1*currentWidth+r.x1]) continue;
            int dx = r.x2 != r.x1, dy = r.y2 != r.y1;
            int x = r.x1-2*dx, y = r.y1-2*dy;
            if (x<0 || y<0 || !textReachability.count(TEXT_AND)) continue;
            for (const auto& [noun,masks] : textReachability) {
                if (!IsNoun(noun) || IsRuleActive(s,{noun,TEXT_YOU})) continue;
                if (std::none_of(masks.begin(), masks.end(), [&](const auto& mask) {
                    return mask[y*currentWidth+x];
                })) continue;
                int object = TextToElement(noun);
                std::vector<std::pair<int,int>> starts;
                for (int i=0; i<s.grid.size(); ++i)
                    if (!reachable[i]) for (auto o : s.grid[i].objects)
                        if (o.element == object) starts.emplace_back(i%currentWidth,i/currentWidth);
                if (starts.empty()) continue;
                auto region = GetReachableCells(s,starts);
                bool win = false;
                for (int i=0; i<s.grid.size(); ++i)
                    if (region[i]) for (auto o : s.grid[i].objects)
                        if (HasProp(s,o.element,P_WIN)) win = true;
                if (!win) continue;
                auto rules = currentlyActive;
                rules.push_back({noun,TEXT_YOU});
                if (TryPushState(rules, "\n -> Form " + GetSolverName(noun) + " AND " +
                                 GetSolverName(r.noun) + " IS YOU",
                                 {{noun,x,y},{TEXT_AND,x+dx,y+dy}})) return true;
                if (enqueuedUsefulTransition || (cancel && cancel->load())) return false;
            }
        }
        for (const auto& anchor : currentLocs) {
            if (anchor.prop != TEXT_OPEN && anchor.prop != TEXT_SHUT) continue;
            int key = TextToElement(anchor.noun);
            bool shared = false;
            for (const auto& r : currentLocs)
                if (r.prop == TEXT_PUSH && r.x1 == anchor.x1 && r.y1 == anchor.y1)
                    shared = true;
            if (!shared) continue;
            bool lock = false, spare = false;
            std::set<int> available;
            for (const auto& cell : s.grid) {
                for (auto obj : cell.objects) {
                    if (obj.element == key) spare = true;
                    if (UnlockPair(s,key,obj.element)) lock = true;
                    if (obj.element < TEXT_BABA && !HasProp(s,obj.element,P_YOU))
                        available.insert(GetElementDef(obj.element).associatedId);
                }
            }
            if (!lock || spare) continue;
            for (int noun : available) {
                if (!movableInventory.count(noun)) continue;
                auto rules = currentlyActive;
                rules.push_back({noun,TEXT_PUSH});
                rules.push_back({noun,anchor.prop});
                if (TryPushState(rules, "\n -> Form " + GetSolverName(noun) + " IS PUSH and " +
                    GetSolverName(noun) + " IS " + GetSolverName(anchor.prop),
                    {{noun,anchor.x1,anchor.y1}})) return true;
                if (enqueuedUsefulTransition) return false;
            }
        }
    }
    for(const auto& p : potentialRules) {
        bool active = false;
        for(const auto& ar : currentlyActive) if(ar.noun == p.noun && ar.prop == p.prop) active = true;
        const bool pair = (p.prop == TEXT_YOU && IsRuleActive(s, {p.noun, TEXT_WIN})) ||
                          (p.prop == TEXT_WIN && IsRuleActive(s, {p.noun, TEXT_YOU}));
        // A blocked WIN can release its noun by sharing another rule's noun.
        const bool relocate = active && p.prop == TEXT_WIN && !movableInventory.count(p.noun)
            && (s.propertyMap[TextToElement(p.noun)] & (P_PUSH | P_STOP));
        if (priorityOnly && !pair && !relocate) continue;
        if (priorityOnly && !relocate && IsRuleActive(s, p)) continue;
        if (active && (!relocate || !priorityOnly)) continue;

        // For YOU + WIN, share the subject first. Sharing a different
        // word can require moving the only copy of the active YOU noun.
        auto anchors = currentLocs;
        if (pair) {
            std::stable_partition(anchors.begin(), anchors.end(),
                [&](const RuleLoc& r) { return r.noun == p.noun; });
        }
        for(const auto& r : anchors) {
            if (cancel && cancel->load()) {
                immediateSolution = "Solver cancelled";
                return true;
            }
            if (relocate && (r.noun != p.noun || r.prop == p.prop)) continue;
            int r_dx = r.x2 - r.x1;
            int r_dy = r.y2 - r.y1;

            auto IsFree = [&](int x, int y) {
                if (x < 0 || x >= currentWidth || y < 0 || y >= currentHeight) return false;
                if (usedRuleCoords.find(y*currentWidth+x) != usedRuleCoords.end()) return false;
                if (!accessible[y*currentWidth+x]) return false;
                const Cell& c = GetCell(s, x, y);
                for(const auto& o : c.objects) {
                    if (HasProp(s, o.element, P_STOP) && !HasProp(s, o.element, P_PUSH)) return false;
                }
                return true;
            };

            auto CanReach = [&](int elem, int tx, int ty) {
                if (textReachability.find(elem) == textReachability.end()) return false;
                if (tx < 0 || tx >= currentWidth || ty < 0 || ty >= currentHeight) return false;
                for(const auto& mask : textReachability[elem]) {
                    if (mask[ty * currentWidth + tx]) return true;
                }
                return false;
            };

            // Iterate canonical reading directions: Right (1,0) and Down (0,1)
            int dirs[2][2] = {{1, 0}, {0, 1}};

            for(int i=0; i<2; i++) {
                int dx = dirs[i][0];
                int dy = dirs[i][1];

                // Determine relation to existing rule 'r'
                // Parallel if direction matches r (or opposite, but we only check positive reading dirs)
                bool isParallel = (dx == r_dx && dy == r_dy) || (dx == -r_dx && dy == -r_dy);
                bool isPerp = !isParallel;

                // 1. Share NOUN (r.noun == p.noun)
                // New Rule: p.noun IS p.prop. Anchor: p.noun (r.x1, r.y1).
                // Must build Forward (Away from anchor).
                // Valid if Perpendicular. (Parallel Forward blocked by existing IS).
                if (r.noun == p.noun && isPerp) {
                    int isX = r.x1 + dx, isY = r.y1 + dy;
                    int prX = r.x1 + 2*dx, prY = r.y1 + 2*dy;

                    if (IsFree(isX, isY) && IsFree(prX, prY)) {
                        if (CanReach(TEXT_IS, isX, isY) && CanReach(p.prop, prX, prY)) {
                            std::vector<Rule> nextRules = currentlyActive;
                            nextRules.push_back(p);
                            if (TryPushState(nextRules, std::string(relocate ? "\n -> Relocate " : "\n -> Form ") +
                                GetSolverName(p.noun) + " IS " + GetSolverName(p.prop) + " (Cross-Noun)",
                                {{TEXT_IS, isX, isY}, {p.prop, prX, prY}, {p.noun, r.x1, r.y1}},
                                "", relocate)) return true;
                            if (relocate && enqueuedUsefulTransition) return false;
                        }
                    }
                }

                // 2. Share PROP (r.prop == p.prop)
                if (relocate) continue;
                // New Rule: p.noun IS p.prop. Anchor: p.prop (r.x3, r.y3).
                // Must build Backward (Before anchor).
                // Valid if Perpendicular. (Parallel Backward blocked by existing IS).
                if (r.prop == p.prop && isPerp) {
                    int isX = r.x3 - dx, isY = r.y3 - dy;
                    int nX = r.x3 - 2*dx, nY = r.y3 - 2*dy;

                    if (IsFree(isX, isY) && IsFree(nX, nY)) {
                        if (CanReach(TEXT_IS, isX, isY) && CanReach(p.noun, nX, nY)) {
                            std::vector<Rule> nextRules = currentlyActive;
                            nextRules.push_back(p);
                            if (TryPushState(nextRules, "\n -> Form " + GetSolverName(p.noun) + " IS " + GetSolverName(p.prop) + " (Cross-Prop)",
                                {{TEXT_IS, isX, isY}, {p.noun, nX, nY}})) return true;
                        }
                    }
                }

                // 3. Share IS
                // New Rule: p.noun IS p.prop. Anchor: IS (r.x2, r.y2).
                // Noun at IS-d, Prop at IS+d.
                // Valid if Perpendicular.
                if (isPerp) {
                    int nX = r.x2 - dx, nY = r.y2 - dy;
                    int prX = r.x2 + dx, prY = r.y2 + dy;

                    if (IsFree(nX, nY) && IsFree(prX, prY)) {
                        if (CanReach(p.noun, nX, nY) && CanReach(p.prop, prX, prY)) {
                            std::vector<Rule> nextRules = currentlyActive;
                            nextRules.push_back(p);
                            if (TryPushState(nextRules, "\n -> Form " + GetSolverName(p.noun) + " IS " + GetSolverName(p.prop) + " (Cross-IS)",
                                {{p.noun, nX, nY}, {p.prop, prX, prY}})) return true;
                        }
                    }
                }

                // 4. Share Noun as Prop (r.noun == p.prop)
                // New Rule: p.noun IS p.prop (where p.prop is r.noun).
                // Anchor: r.noun (r.x1, r.y1).
                // Must build Backward (Before anchor).
                // Valid if Perpendicular OR Parallel (Chaining: X IS A IS B).
                if (r.noun == p.prop) {
                    int isX = r.x1 - dx, isY = r.y1 - dy;
                    int nX = r.x1 - 2*dx, nY = r.y1 - 2*dy;

                    if (IsFree(isX, isY) && IsFree(nX, nY)) {
                        if (CanReach(TEXT_IS, isX, isY) && CanReach(p.noun, nX, nY)) {
                            std::vector<Rule> nextRules = currentlyActive;
                            nextRules.push_back(p);
                            if (TryPushState(nextRules, "\n -> Form " + GetSolverName(p.noun) + " IS " + GetSolverName(p.prop) + " (Chain-Into-Noun)",
                                {{TEXT_IS, isX, isY}, {p.noun, nX, nY}})) return true;
                        }
                    }
                }

                // 5. Share Prop as Noun (r.prop == p.noun)
                // New Rule: p.noun IS p.prop (where p.noun is r.prop).
                // Anchor: r.prop (r.x3, r.y3).
                // Must build Forward (After anchor).
                // Valid if Perpendicular OR Parallel (Chaining: A IS B IS C).
                if (r.prop == p.noun) {
                    int isX = r.x3 + dx, isY = r.y3 + dy;
                    int prX = r.x3 + 2*dx, prY = r.y3 + 2*dy;

                    if (IsFree(isX, isY) && IsFree(prX, prY)) {
                        if (CanReach(TEXT_IS, isX, isY) && CanReach(p.prop, prX, prY)) {
                            std::vector<Rule> nextRules = currentlyActive;
                            nextRules.push_back(p);
                            if (TryPushState(nextRules, "\n -> Form " + GetSolverName(p.noun) + " IS " + GetSolverName(p.prop) + " (Chain-From-Prop)",
                                {{TEXT_IS, isX, isY}, {p.prop, prX, prY}})) return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}
