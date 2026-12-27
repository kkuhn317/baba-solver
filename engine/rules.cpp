#include "../game.h"
#include <algorithm>

// --- RULE PARSER ---
void ParseRules(GameState& state) {
    for (int i = 0; i < 100; i++) state.propertyMap[i] = 0;
    state.transformRules.clear();

    auto CheckRule = [&](int n, int i, int p) {
        if (IsNoun(n) && i == TEXT_IS) {
            if (IsProperty(p)) state.propertyMap[TextToElement(n)] |= TextToProp(p);
            else if (IsNoun(p)) {
                std::pair<int,int> rule{TextToElement(n), TextToElement(p)};
                auto& rules = state.transformRules;
                if (std::find(rules.begin(), rules.end(), rule) == rules.end())
                    rules.push_back(rule);
            }
        }
    };

    // Horizontal
    for (int y = 0; y < currentHeight; y++) {
        for (int x = 0; x < currentWidth - 2; x++) {
            Cell& midCell = GetCell(state, x+1, y);
            if (midCell.objects.empty()) continue;

            int mid = midCell.objects[0].element;
            if (mid != TEXT_IS) continue;

            Cell& left = GetCell(state, x, y);
            Cell& right = GetCell(state, x+2, y);

            if (!left.objects.empty() && !right.objects.empty()) {
                CheckRule(left.objects[0].element, mid, right.objects[0].element);
            }
        }
    }
    // Vertical
    for (int x = 0; x < currentWidth; x++) {
        for (int y = 0; y < currentHeight - 2; y++) {
            Cell& midCell = GetCell(state, x, y+1);
            if (midCell.objects.empty()) continue;

            int mid = midCell.objects[0].element;
            if (mid != TEXT_IS) continue;

            Cell& up = GetCell(state, x, y);
            Cell& down = GetCell(state, x, y+2);

            if (!up.objects.empty() && !down.objects.empty()) {
                CheckRule(up.objects[0].element, mid, down.objects[0].element);
            }
        }
    }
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
