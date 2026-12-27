#include "../game.h"
#include <algorithm>

// --- INTERACTIONS (SINK, etc.) ---
void ProcessInteractions(GameState& state, std::vector<SinkEvent>* events) {
    for(auto& cell : state.grid) {
        if(cell.objects.empty()) continue;

        bool changed = true;
        while(changed) {
            changed = false;

            // DEFEAT Logic
            bool hasDefeat = false;
            for(const auto& o : cell.objects) {
                if(HasProp(state, o.element, P_DEFEAT)) { hasDefeat = true; break; }
            }
            if(hasDefeat) {
                for(int i=0; i<cell.objects.size(); ) {
                    if(HasProp(state, cell.objects[i].element, P_YOU)) {
                        cell.objects.erase(cell.objects.begin() + i);
                        changed = true;
                    } else i++;
                }
                if(changed) continue;
            }

            int sinkIdx = -1;
            int targetIdx = -1;

            for(int i=0; i<cell.objects.size(); i++) {
                if(HasProp(state, cell.objects[i].element, P_SINK)) {
                    // Find a target
                    for(int j=0; j<cell.objects.size(); j++) {
                        if(i == j) continue;
                        // Found a pair
                        sinkIdx = i;
                        targetIdx = j;
                        break;
                    }
                }
                if(sinkIdx != -1) break;
            }

            if(sinkIdx != -1 && targetIdx != -1) {
                if (events) events->push_back({static_cast<int>(&cell - state.grid.data()),
                    cell.objects[sinkIdx].element, cell.objects[targetIdx].element});
                // Remove larger index first to keep smaller index valid
                int first = (std::max)(sinkIdx, targetIdx);
                int second = (std::min)(sinkIdx, targetIdx);

                cell.objects.erase(cell.objects.begin() + first);
                cell.objects.erase(cell.objects.begin() + second);
                changed = true;
            }

            // HOT / MELT Logic
            bool hasHot = false;
            for(const auto& o : cell.objects) {
                if(HasProp(state, o.element, P_HOT)) { hasHot = true; break; }
            }

            if (hasHot) {
                for(int i=0; i<cell.objects.size(); ) {
                    if(HasProp(state, cell.objects[i].element, P_MELT)) {
                        cell.objects.erase(cell.objects.begin() + i);
                        changed = true;
                    } else {
                        i++;
                    }
                }
            }
        }
    }
}

// --- WIN CHECK ---
void CheckWin(GameState& state) {
    state.hasWon = false;
    for(const auto& cell : state.grid) {
        bool isYou = false, isWin = false;
        for(const auto& o : cell.objects) {
            if(HasProp(state, o.element, P_YOU)) isYou = true;
            if(HasProp(state, o.element, P_WIN)) isWin = true;
        }
        if(isYou && isWin) {
            state.hasWon = true;
            return;
        }
    }
}
