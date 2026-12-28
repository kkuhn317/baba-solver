#include "movement.h"
#include <algorithm>
#include <vector>

// Check the whole chain before modifying it. A matching object is consumed
// on contact, even when it would otherwise block or be pushed.
static bool CanAdvance(const GameState& state, int mover, int x, int y, int dx, int dy) {
    if (!dx && !dy) return false;
    int nx = x+dx, ny = y+dy;
    if (nx < 0 || nx >= currentWidth || ny < 0 || ny >= currentHeight) return false;
    bool matched = false;
    for (auto obj : GetCell(state,nx,ny).objects) {
        if (!matched && UnlockPair(state,mover,obj.element)) {
            matched = true;
            continue;
        }
        if (HasProp(state,obj.element,P_PUSH)) {
            if (!CanAdvance(state,obj.element,nx,ny,dx,dy)) return false;
        } else if (HasProp(state,obj.element,P_STOP)) return false;
    }
    return true;
}

bool CanMove(const GameState& state, int x, int y, int dx, int dy) {
    for (auto obj : GetCell(state,x,y).objects)
        if (HasProp(state,obj.element,P_YOU) || HasProp(state,obj.element,P_PUSH))
            return CanAdvance(state,obj.element,x,y,dx,dy);
    // The push search can probe a walking position before moving YOU there.
    return CanAdvance(state,EMPTY,x,y,dx,dy);
}

static void Advance(GameState& state, int x, int y, size_t index, int dx, int dy,
                    std::vector<CollisionEvent>* events) {
    auto& source = GetCell(state,x,y).objects;
    int mover = source[index].element;
    int nx = x+dx, ny = y+dy;
    auto& target = GetCell(state,nx,ny).objects;
    bool consumed = false;
    bool pushed = false;
    for (size_t i=0; i<target.size();) {
        int other = target[i].element;
        if (!consumed && UnlockPair(state,mover,other)) {
            if (events) events->push_back({ny*currentWidth+nx,mover,other,true});
            target.erase(target.begin()+i);
            consumed = true;
        } else if (HasProp(state,other,P_PUSH)) {
            if (!pushed) {
                Advance(state,nx,ny,i,dx,dy,events);
                pushed = true;
            } else {
                // Stacked pieces advance together. Don't push the first one twice.
                GetCell(state,nx+dx,ny+dy).objects.push_back(target[i]);
                target.erase(target.begin()+i);
            }
        } else ++i;
    }
    if (!consumed) target.push_back({mover});
    source.erase(source.begin()+index);
}

void DoMove(GameState& state, int dx, int dy, bool recordUndo, std::vector<CollisionEvent>* events) {
    if (recordUndo) undoStack.push_back(state);
    
    struct M { int x, y, idx; };
    std::vector<M> moves;
    
    for(int y=0; y<currentHeight; y++) {
        for(int x=0; x<currentWidth; x++) {
            Cell& c = GetCell(state, x, y);
            for(int i=0; i<c.objects.size(); i++) {
                if(HasProp(state, c.objects[i].element, P_YOU)) {
                    moves.push_back({x, y, i});
                }
            }
        }
    }

    if (dx > 0) std::sort(moves.begin(), moves.end(), [](const M& a, const M& b){ return a.x > b.x; });
    else if (dx < 0) std::sort(moves.begin(), moves.end(), [](const M& a, const M& b){ return a.x < b.x; });
    else if (dy > 0) std::sort(moves.begin(), moves.end(), [](const M& a, const M& b){ return a.y > b.y; });
    else std::sort(moves.begin(), moves.end(), [](const M& a, const M& b){ return a.y < b.y; });

    for(auto& m : moves) {
        auto& source = GetCell(state,m.x,m.y).objects;
        for (size_t i=0; i<source.size(); ++i) {
            int mover = source[i].element;
            if (HasProp(state,mover,P_YOU) && CanAdvance(state,mover,m.x,m.y,dx,dy)) {
                Advance(state,m.x,m.y,i,dx,dy,events);
                break;
            }
        }
    }
}
