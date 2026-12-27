#pragma once
#include "../game.h"
#include <map>

struct RuleGoalLayout {
    int cells[3];
    int recoveryPenalty = 0;
};

struct RuleSearchContext {
    int noun = -1;
    int prop = -1;
    std::vector<bool> blocked;
    std::vector<RuleGoalLayout> layouts;
    std::map<int, std::vector<int>> reverseDistances;
    int constrainedElement = -1;
    std::vector<bool> routeCells;
    int bestRecoveryPenalty = 0;
};

std::vector<int> BuildReversePushDistances(const std::vector<bool>& blocked, int target);
RuleSearchContext BuildRuleSearchContext(const GameState& state, int noun, int prop);
int GetRulePushHeuristic(const GameState& state, const RuleSearchContext& context);
int GetHeuristic(const GameState& state, const RuleSearchContext* ruleContext);
bool IsBoardCorner(int x, int y);
bool IsGoalCellForElement(const RuleSearchContext& context, int element, int cell);
bool HasElementAt(const GameState& state, int element, int cell);
bool HasPreferredRuleLayout(const GameState& state, const RuleSearchContext& context);
