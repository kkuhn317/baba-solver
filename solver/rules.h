#pragma once
#include "../solver.h"

struct RuleLoc {
    int noun, prop;
    int x1, y1, x2, y2, x3, y3; // Noun, IS, Prop coords
};

bool IsRuleActive(const GameState& state, const Rule& rule);
std::vector<RuleLoc> GetRuleLocations(const GameState& state);
std::string GetSolverName(int e);
