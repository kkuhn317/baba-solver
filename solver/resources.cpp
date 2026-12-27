#include "expansion.h"
#include "pathfinding.h"
#include "../movement.h"

void LogicSolver::Expansion::Analyze() {
    reachable = GetReachableCells(s, players);
    accessible = GetAccessibleCells(reachable);
    currentLocs = GetRuleLocations(s);
    potentialRules = GetPotentialRules(s);
    auto IsPushable = [&](int x, int y) {
        bool isPush = false;
        const Cell& c = GetCell(s, x, y);
        for(const auto& o : c.objects) if(HasProp(s, o.element, P_PUSH)) isPush = true;
        if(!isPush) return false;

        int dx[] = {1, -1, 0, 0};
        int dy[] = {0, 0, 1, -1};
        for(int i=0; i<4; i++) {
            int px = x - dx[i];
            int py = y - dy[i];
            if(px>=0 && px<currentWidth && py>=0 && py<currentHeight && reachable[py*currentWidth+px]) {
                if(CanMove(s, x, y, dx[i], dy[i])) return true;
            }
        }
        return false;
    };

    for (const auto& r : currentLocs) {
        if (!IsRuleActive(s, {r.noun, r.prop})) continue;
        bool nP = IsPushable(r.x1, r.y1);
        bool iP = IsPushable(r.x2, r.y2);
        bool pP = IsPushable(r.x3, r.y3);
        if (nP || iP || pP) {
            currentlyActive.push_back({r.noun, r.prop});
            activeRuleInfos.push_back({{r.noun, r.prop}, !nP, !iP, !pP});
        } else {
            fixedRules.push_back({r.noun, r.prop});
        }
        usedRuleCoords.insert(r.y1 * currentWidth + r.x1);
        usedRuleCoords.insert(r.y2 * currentWidth + r.x2);
        usedRuleCoords.insert(r.y3 * currentWidth + r.x3);
    }

    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            if (accessible[y*currentWidth+x]) {
                const Cell& c = GetCell(s, x, y);
                for(const auto& o : c.objects) {
                    if (o.element >= TEXT_BABA) {
                        if (IsPushable(x, y)) {
                            // A cross can borrow an active word. Only loose words
                            // count as extra inventory for independent rules.
                            if (!usedRuleCoords.count(y*currentWidth+x)) {
                                movableInventory[o.element]++;
                            }
                            textReachability[o.element].push_back(GetPushableReach(s, x, y));
                        }
                    }
                }
            }
        }
    }
}

bool LogicSolver::Expansion::CheckResources(const std::vector<Rule>& targetRules) const {
    std::map<int, int> inv = movableInventory;
    std::vector<ActiveRuleInfo> slots = activeRuleInfos;
    std::vector<bool> ruleSatisfied(targetRules.size(), false);
    auto HasResources = [&](const std::map<int, int>& required) {
        for (const auto& [element, count] : required) {
            if (inv[element] < count) return false;
        }
        return true;
    };
    auto ConsumeResources = [&](const std::map<int, int>& required) {
        for (const auto& [element, count] : required) inv[element] -= count;
    };

    // 1. Exact Matches (Maintenance)
    for(size_t i=0; i<targetRules.size(); i++) {
        for(auto it = slots.begin(); it != slots.end(); ++it) {
            if (it->rule.noun == targetRules[i].noun && it->rule.prop == targetRules[i].prop) {
                slots.erase(it);
                ruleSatisfied[i] = true;
                break;
            }
        }
    }

    // 2. Partial Matches (Adaptation)
    for(size_t i=0; i<targetRules.size(); i++) {
        if (ruleSatisfied[i]) continue;
        const Rule& tr = targetRules[i];

        for(auto it = slots.begin(); it != slots.end(); ++it) {
            bool match = true;
            if (it->nounFixed && it->rule.noun != tr.noun) match = false;
            if (it->propFixed && it->rule.prop != tr.prop) match = false;

            if (match) {
                int costNoun = (it->rule.noun == tr.noun) ? 0 : 1;
                int costIs   = 0;
                int costProp = (it->rule.prop == tr.prop) ? 0 : 1;

                std::map<int, int> required;
                required[tr.noun] += costNoun;
                required[TEXT_IS] += costIs;
                required[tr.prop] += costProp;
                if (HasResources(required)) {
                    ConsumeResources(required);

                    // Recycle replaced components
                    if (costNoun == 1 && !it->nounFixed) inv[it->rule.noun]++;
                    if (costProp == 1 && !it->propFixed) inv[it->rule.prop]++;

                    slots.erase(it);
                    ruleSatisfied[i] = true;
                    break;
                }
            }
        }
    }

    // 3. Dismantle remaining slots
    for(const auto& s : slots) {
        if (!s.nounFixed) inv[s.rule.noun]++;
        if (!s.isFixed)   inv[TEXT_IS]++;
        if (!s.propFixed) inv[s.rule.prop]++;
    }

    // 4. Build from Scratch
    for(size_t i=0; i<targetRules.size(); i++) {
        if (ruleSatisfied[i]) continue;
        const Rule& tr = targetRules[i];

        std::map<int, int> required;
        required[tr.noun]++;
        required[TEXT_IS]++;
        required[tr.prop]++;
        if (HasResources(required)) {
            ConsumeResources(required);
            ruleSatisfied[i] = true;
        }
    }

    for(bool b : ruleSatisfied) if(!b) return false;
    return true;
}
