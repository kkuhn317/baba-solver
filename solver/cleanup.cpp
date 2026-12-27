#include "transitions.h"
#include "pathfinding.h"
#include "search_node.h"

namespace {
struct Push {
    int x, y, dx, dy;
    char input;
};

// Reconnect retained pushes with fresh walks. The old walks may have
// depended on a word being temporarily out of the way.
std::string Reconnect(const GameState& start, const std::vector<Push>& pushes,
                      size_t first, size_t second, size_t count, int winX, int winY,
                      const std::string& finalBoard, size_t limit,
                      const std::atomic<bool>* cancel, int& budget) {
    GameState board = start;
    std::string path;
    for (size_t i = 0; i <= pushes.size(); ++i) {
        if ((i >= first && i < first + count) || (i >= second && i < second + count)) continue;
        if (budget <= 0 || (cancel && cancel->load()) || MultiplePlayers(board)) return {};
        auto [x,y] = FindPlayerPos(board);
        if (x < 0) return {};
        bool finish = i == pushes.size();
        int tx = finish ? winX : pushes[i].x;
        int ty = finish ? winY : pushes[i].y;
        auto segment = GetWalkPath(board, x, y, tx, ty);
        if (segment.empty() && (x != tx || y != ty)) return {};
        if (!finish) segment += pushes[i].input;
        if (path.size() + segment.size() >= limit) return {};
        for (char input : segment) {
            if (--budget < 0 || (cancel && cancel->load())) return {};
            board = MakeMove(board, (input=='R')-(input=='L'), (input=='D')-(input=='U'));
            path += input;
            if (board.hasWon) return SerializeState(board) == finalBoard ? path : std::string{};
        }
    }
    return {};
}
}

std::string CleanSolution(const GameState& start, const std::string& moves,
                          const std::atomic<bool>* cancel) {
    // Keep cleanup bounded even on very long replays. No speculative
    // shortcut is returned until it has been played through the engine.
    if (moves.empty() || moves.size() > 1500 || start.hasWon) return moves;
    std::string best = moves;
    int budget = 6000;
    for (int pass = 0; pass < 4 && budget > 0; ++pass) {
        std::vector<Push> pushes;
        GameState board = start;
        size_t played = 0;
        for (char input : best) {
            if ((cancel && cancel->load()) || --budget < 0) return best;
            if (MultiplePlayers(board)) return best;
            auto [x,y] = FindPlayerPos(board);
            if (x < 0) return best;
            int dx = (input=='R')-(input=='L'), dy = (input=='D')-(input=='U');
            if (!dx && !dy) return best;
            int tx = x + dx, ty = y + dy;
            if (tx >= 0 && ty >= 0 && tx < currentWidth && ty < currentHeight) {
                for (const auto& obj : GetCell(board, tx, ty).objects) {
                    if (!HasProp(board, obj.element, P_PUSH)) continue;
                    pushes.push_back({x,y,dx,dy,input});
                    break;
                }
            }
            board = MakeMove(board, dx, dy);
            ++played;
            if (board.hasWon) break;
        }
        if (!board.hasWon) return best;
        best.resize(played);
        auto [winX,winY] = FindPlayerPos(board);
        if (winX < 0) return best;
        auto finalBoard = SerializeState(board);
        auto shorter = Reconnect(start, pushes, 0, 0, 0, winX, winY, finalBoard,
                                 best.size(), cancel, budget);
        if (!shorter.empty()) best = shorter;
        bool changed = false;
        for (size_t i = 0; i < pushes.size() && !changed; ++i) {
            const auto& a = pushes[i];
            for (size_t j = i+1; j < pushes.size(); ++j) {
                const auto& b = pushes[j];
                if (b.dx != -a.dx || b.dy != -a.dy ||
                    b.x != a.x + 3*a.dx || b.y != a.y + 3*a.dy) continue;
                // The player stands one square behind the word on each
                // side. Match runs from the outside in, even across walks
                // and pushes of unrelated words.
                size_t length = 1;
                while (i+length < j-length) {
                    const auto& u = pushes[i+length];
                    const auto& v = pushes[j-length];
                    int n = static_cast<int>(length);
                    if (u.input != a.input || v.input != b.input ||
                        u.x != a.x+n*a.dx || u.y != a.y+n*a.dy ||
                        v.x != b.x+n*a.dx || v.y != b.y+n*a.dy) break;
                    ++length;
                }
                shorter = Reconnect(start, pushes, i, j-length+1, length, winX, winY,
                                    finalBoard, best.size(), cancel, budget);
                if (budget <= 0 || (cancel && cancel->load())) return best;
                if (!shorter.empty()) {
                    best = shorter;
                    changed = true;
                    break;
                }
            }
        }
        if (!changed) break;
    }
    return best;
}
