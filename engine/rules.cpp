#include "../game.h"
#include "sentences.h"
#include <algorithm>

// --- RULE PARSER ---
void ParseRules(GameState& state) {
    std::fill(std::begin(state.propertyMap),std::end(state.propertyMap),0);
    state.transformRules.clear();

    VisitRules(state, [&](int noun, int predicate, int, int, int, int, int, int) {
        int from = TextToElement(noun);
        if (IsProperty(predicate)) {
            state.propertyMap[from] |= TextToProp(predicate);
        } else {
            auto rule = std::make_pair(from, TextToElement(predicate));
            auto& rules = state.transformRules;
            if (std::find(rules.begin(), rules.end(), rule) == rules.end())
                rules.push_back(rule);
        }
    });
}

bool HasProp(const GameState& state, int e, PropFlags f) {
    if (e >= TEXT_BABA) return (f == P_PUSH);
    return (state.propertyMap[e] & f);
}

void ProcessTransformations(GameState& state) {
    if (state.transformRules.empty()) return;

    for(auto& cell : state.grid) {
        if(cell.objects.empty()) continue;

        std::vector<Object> newObjects;
        bool changed = false;

        for(const auto& obj : cell.objects) {
            // X IS X protects X from other transformations.
            if (std::find(state.transformRules.begin(), state.transformRules.end(),
                          std::make_pair(obj.element, obj.element)) != state.transformRules.end()) {
                newObjects.push_back(obj);
                continue;
            }
            bool transformed = false;
            for(const auto& rule : state.transformRules) {
                if(rule.first == obj.element) {
                    newObjects.push_back({rule.second});
                    transformed = true;
                }
            }

            if(transformed) {
                changed = true;
            } else {
                newObjects.push_back(obj);
            }
        }

        if(changed) {
            cell.objects = newObjects;
        }
    }
}
