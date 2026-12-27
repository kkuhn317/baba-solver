#pragma once
#include "../game.h"

// Visit each subject/predicate pair once per sentence, keeping the physical
// coordinates for the planner. AND lists extend away from IS on either side.
template<class Visit>
void VisitRules(const GameState& state, Visit visit) {
    auto inside = [](int x, int y) {
        return x >= 0 && x < currentWidth && y >= 0 && y < currentHeight;
    };
    auto contains = [&](int x, int y, int word) {
        if (!inside(x,y)) return false;
        for (auto obj : GetCell(state,x,y).objects)
            if (obj.element == word) return true;
        return false;
    };
    auto sentence = [&](int x, int y, int dx, int dy) {
        if (!contains(x,y,TEXT_IS)) return;
        for (int a=x-dx, b=y-dy; inside(a,b); a-=2*dx, b-=2*dy) {
            bool subject = false;
            for (auto n : GetCell(state,a,b).objects) {
                if (!IsNoun(n.element)) continue;
                subject = true;
                for (int c=x+dx, d=y+dy; inside(c,d); c+=2*dx, d+=2*dy) {
                    bool predicate = false;
                    for (auto p : GetCell(state,c,d).objects) {
                        if (!IsProperty(p.element) && !IsNoun(p.element)) continue;
                        predicate = true;
                        visit(n.element, p.element, a,b,x,y,c,d);
                    }
                    if (!predicate || !contains(c+dx,d+dy,TEXT_AND)) break;
                }
            }
            if (!subject || !contains(a-dx,b-dy,TEXT_AND)) break;
        }
    };
    for (int y=0; y<currentHeight; ++y)
        for (int x=1; x<currentWidth-1; ++x) sentence(x,y,1,0);
    for (int x=0; x<currentWidth; ++x)
        for (int y=1; y<currentHeight-1; ++y) sentence(x,y,0,1);
}
