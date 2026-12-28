#pragma once
#include "rules.h"
#include <map>
#include <set>
#include <tuple>

// Per-node analysis and strategies share one board. Queue and solution
// history live on the solver and survive calls to NextSolution.
struct LogicSolver::Expansion {
    LogicSolver& solver;
    LogicNode& current;
    GameState& s;
    const std::atomic<bool>* cancel;
    const SolverProgressCallback& progress;
    std::vector<std::pair<int, int>> players;
    std::vector<bool> reachable, accessible;
    std::vector<Rule> potentialRules;
    std::map<int, int> movableInventory;
    std::vector<Rule> fixedRules;
    std::vector<RuleLoc> currentLocs;

    // Identify Fixed vs Mutable Rules (And populate usedRuleCoords)
    std::vector<Rule> currentlyActive;
    struct ActiveRuleInfo {
        Rule rule;
        bool nounFixed;
        bool isFixed;
        bool propFixed;
    };
    std::vector<ActiveRuleInfo> activeRuleInfos;
    std::set<int> usedRuleCoords;
    std::map<int, std::vector<std::vector<bool>>> textReachability;
    std::string immediateSolution;
    bool enqueuedUsefulTransition = false;

    void Analyze();
    bool CheckResources(const std::vector<Rule>& targetRules) const;
    bool TryPushState(const std::vector<Rule>& rules, const std::string& step,
                      const std::vector<std::tuple<int,int,int>>& placements,
                      const std::string& lastBrokenRule = "", bool relocating = false);
    bool TryBoardPush();
    bool TryCorridor();
    bool TryUnlock();
    bool TrySinkHazard();
    bool PrepareUnlock();
    std::string TryRuleChanges();
    bool TryCrossRules(bool priorityOnly);
    std::string TrySwaps();
    std::string NeutralizeHazards();
    void ClearBlockages();
    std::string Run(int iteration);
};
