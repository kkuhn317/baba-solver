#include "expansion.h"

std::string LogicSolver::Expansion::TryRuleChanges() {
    // STRATEGY 1: Break Active Rule
    for(size_t i=0; !current.resume && i<currentlyActive.size(); i++) {
        if (currentlyActive[i].ToString() == current.lastFormedRule) continue;
        std::vector<Rule> nextRules = currentlyActive;
        nextRules.erase(nextRules.begin() + i);

        // Losing the final YOU rule is a terminal state, not a useful
        // logic branch. Retain the branch when some other fixed or
        // mutable YOU rule continues to provide control.
        if (currentlyActive[i].prop == TEXT_YOU) {
            bool retainsYou = false;
            for (const auto& rule : fixedRules) if (rule.prop == TEXT_YOU) retainsYou = true;
            for (const auto& rule : nextRules) if (rule.prop == TEXT_YOU) retainsYou = true;
            if (!retainsYou) continue;
        }
        if (TryPushState(nextRules, "\n -> Break " + GetSolverName(currentlyActive[i].noun) + " IS " + GetSolverName(currentlyActive[i].prop), {},
                         currentlyActive[i].ToString())) {
            return immediateSolution;
        }
        if (cancel && cancel->load()) return "Solver cancelled";
    }

    // STRATEGY 2: Form New Rule (from Inventory)
    for(size_t index = current.nextRule; index < potentialRules.size(); ++index) {
        const auto& p = potentialRules[index];
        if (p.ToString() == current.lastBrokenRule) continue;
        // Check if p is already active
        bool active = false;
        for(const auto& ar : currentlyActive) if(ar.noun == p.noun && ar.prop == p.prop) active = true;
        if(active) continue;

        std::vector<Rule> nextRules = currentlyActive;
        nextRules.push_back(p);

        if(CheckResources(nextRules)) {
            if (TryPushState(nextRules, "\n -> Form " + GetSolverName(p.noun) + " IS " + GetSolverName(p.prop), {})) {
                return immediateSolution;
            }
            if (cancel && cancel->load()) return "Solver cancelled";
            if (enqueuedUsefulTransition) {
                // Resume after this rule, including the later strategies.
                current.resume = true;
                current.nextRule = index + 1;
                solver.deferred.push_back(std::move(current));
                break;
            }
        }
    }
    return {};
}

std::string LogicSolver::Expansion::TrySwaps() {
    // STRATEGY 4: Swap Active -> New
    for(size_t i=0; i<currentlyActive.size(); i++) {
        for(const auto& p : potentialRules) {
            bool active = false;
            for(const auto& ar : currentlyActive) if(ar.noun == p.noun && ar.prop == p.prop) active = true;
            if(active) continue;

            if (currentlyActive[i].noun == p.noun && currentlyActive[i].prop == p.prop) continue;

            std::vector<Rule> nextRules = currentlyActive;
            nextRules.erase(nextRules.begin() + i);
            nextRules.push_back(p);

            if(CheckResources(nextRules)) {
                 // Find location of currentlyActive[i] to swap
                 std::vector<std::tuple<int, int, int>> places;
                 for(const auto& r : currentLocs) {
                     if(r.noun == currentlyActive[i].noun && r.prop == currentlyActive[i].prop) {
                         if(p.noun != r.noun) places.push_back({p.noun, r.x1, r.y1});
                         if(p.prop != r.prop) places.push_back({p.prop, r.x3, r.y3});
                         break;
                     }
                 }
                 if (TryPushState(nextRules, "\n -> Break " + GetSolverName(currentlyActive[i].noun) + " IS " + GetSolverName(currentlyActive[i].prop) +
                                         ", Form " + GetSolverName(p.noun) + " IS " + GetSolverName(p.prop), places)) return immediateSolution;
            }
        }
    }
    return {};
}
