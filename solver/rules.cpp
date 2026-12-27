#include "rules.h"
#include "../engine/sentences.h"
#include "heuristics.h"
#include <algorithm>
#include <set>

bool IsRuleActive(const GameState& state, const Rule& rule) {
    if (IsProperty(rule.prop)) {
        return (state.propertyMap[TextToElement(rule.noun)] & TextToProp(rule.prop)) != 0;
    }
    if (IsNoun(rule.prop)) {
        int from = TextToElement(rule.noun);
        int to = TextToElement(rule.prop);
        for (const auto& transform : state.transformRules) {
            if (transform.first == from && transform.second == to) return true;
        }
    }
    return false;
}

std::vector<Rule> GetPotentialRules(const GameState& s) {
    std::set<int> nouns, props;
    std::map<int, int> nounCounts;
    bool hasIs = false;
    for(const auto& cell : s.grid) {
        for(const auto& o : cell.objects) {
            if (IsNoun(o.element)) {
                nouns.insert(o.element);
                nounCounts[o.element]++;
            }
            if (IsProperty(o.element)) props.insert(o.element);
            if (o.element == TEXT_IS) hasIs = true;
        }
    }
    std::vector<Rule> potential;
    if (!hasIs) return potential;

    for (int n : nouns) {
        for (int p : props) {
            // FIX: Don't allow "X IS IS"
            if (p == TEXT_IS) continue;
            potential.push_back({n, p});
        }
        // Transformation Rules (Noun IS Noun)
        for (int n2 : nouns) {
            // X IS X requires two physically distinct copies of TEXT_X.
            if (n == n2 && nounCounts[n] < 2) continue;
            if (n == n2) {
                // A trapped copy may still be useful as a fixed cross-rule
                // anchor, but only if two distinct occurrences and an IS can
                // actually reach the slots of one legal layout.
                RuleSearchContext context = BuildRuleSearchContext(s, n, n2);
                if (GetRulePushHeuristic(s, context) >= 1000) continue;
            }
            potential.push_back({n, n2});
        }
    }

    // Prefer rules that commonly solve or remove hazards. Transformations are
    // still considered, but only after direct property solutions.
    std::sort(potential.begin(), potential.end(), [](const Rule& a, const Rule& b) {
        auto priority = [](int p) {
            if (p == TEXT_WIN) return 0;
            if (p == TEXT_YOU) return 1;
            if (p == TEXT_MELT) return 2;
            if (p == TEXT_PUSH) return 3;
            if (IsNoun(p)) return 4;
            return 5;
        };
        int aPriority = priority(a.prop);
        int bPriority = priority(b.prop);
        if (aPriority != bPriority) return aPriority < bPriority;
        return a.noun < b.noun;
    });

    return potential;
}

std::vector<RuleLoc> GetRuleLocations(const GameState& state) {
    std::vector<RuleLoc> rules;
    VisitRules(state, [&](int n, int p, int a, int b, int x, int y, int c, int d) {
        rules.push_back({n,p,a,b,x,y,c,d});
    });
    return rules;
}

std::string GetSolverName(int e) {
    std::string name = GetElementName(e);
    if (name.length() > 5 && name.substr(0, 5) == "TEXT_") {
        return name.substr(5);
    }
    return name;
}
