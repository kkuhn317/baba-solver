#include "../solver.h"
#include "../solver/transitions.h"
#include "../solver/pathfinding.h"
#include "../levels.h"
#include "../engine/campaign.h"

#include <algorithm>
#include <atomic>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

static void Require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

static void RequireDerivedStateMatchesBoard(const GameState& state) {
    GameState reparsed = state;
    ParseRules(reparsed);

    for (int i = 0; i < ELEMENT_COUNT; ++i) {
        Require(reparsed.propertyMap[i] == state.propertyMap[i],
                "propertyMap disagrees with the text on the board at element " + std::to_string(i));
    }

    auto expectedTransforms = reparsed.transformRules;
    auto actualTransforms = state.transformRules;
    std::sort(expectedTransforms.begin(), expectedTransforms.end());
    std::sort(actualTransforms.begin(), actualTransforms.end());
    Require(expectedTransforms == actualTransforms,
            "transformRules disagree with the text on the board");
}

static GameState ReplayMoves(GameState state, const std::string& moves) {
    for (char move : moves) {
        int dx = 0;
        int dy = 0;
        if (move == 'L') dx = -1;
        else if (move == 'R') dx = 1;
        else if (move == 'U') dy = -1;
        else if (move == 'D') dy = 1;
        else throw std::runtime_error(std::string("unexpected move character: ") + move);

        state = MakeMove(state, dx, dy);
        RequireDerivedStateMatchesBoard(state);
    }
    return state;
}

static std::string ExtractMoves(const std::string& solution) {
    const std::string marker = "MOVES: ";
    size_t start = solution.rfind(marker);
    Require(start != std::string::npos, "logic solution did not include a replayable MOVES field");
    start += marker.size();
    size_t end = solution.find('\n', start);
    return solution.substr(start, end == std::string::npos ? end : end - start);
}

static void TestEveryGeneratedStateCanBeReparsed() {
    LoadLevel(0, nullptr);
    GameState state = currentState;
    RequireDerivedStateMatchesBoard(state);

    // Exercise walking, pushing, and blocked inputs while checking the central invariant.
    state = ReplayMoves(state, "RRRRDDDDLLLLUUUURRDDLL");
    RequireDerivedStateMatchesBoard(state);
}

static void TestLogicSolutionReplaysToAWin() {
    LoadLevel(0, nullptr);
    GameState start = currentState;
    LogicSolver solver(start);
    std::string solution = solver.NextSolution();

    Require(solution != "No Logic Solution", "logic solver failed the basic level");
    Require(solution != "Logic Solver Timeout", "logic solver timed out on the basic level");

    std::string moves = ExtractMoves(solution);
    GameState finalState = ReplayMoves(start, moves);
    Require(finalState.hasWon, "reported logic solution does not replay to a win");
}

static GameState MakeRuleFormationLevel() {
    currentWidth = 8;
    currentHeight = 8;
    GameState state;
    state.grid.resize(currentWidth * currentHeight);

    auto put = [&](int x, int y, int element) {
        GetCell(state, x, y).objects.push_back({element});
    };

    // Active player rule and player.
    put(1, 7, TEXT_BABA);
    put(2, 7, TEXT_IS);
    put(3, 7, TEXT_YOU);
    put(5, 5, BABA);

    // FLAG, IS and WIN must each be legally pushed into row 1.
    put(1, 2, TEXT_FLAG);
    put(2, 3, TEXT_IS);
    put(3, 2, TEXT_WIN);
    put(6, 1, FLAG);

    ParseRules(state);
    CheckWin(state);
    return state;
}

static void TestReverseRuleSearchAndCacheReplay() {
    GameState start = MakeRuleFormationLevel();
    std::string first = SolveOptimized(start, TEXT_FLAG, TEXT_WIN, 200000);
    Require(!first.empty(), "reverse rule search failed to form FLAG IS WIN");
    GameState firstResult = ReplayMoves(start, first);
    Require((firstResult.propertyMap[FLAG] & P_WIN) != 0,
            "reverse rule-search path did not form FLAG IS WIN");

    std::string cached = SolveOptimized(start, TEXT_FLAG, TEXT_WIN, 200000);
    Require(cached == first, "cached rule-search path differs from the validated path");
    GameState cachedResult = ReplayMoves(start, cached);
    Require((cachedResult.propertyMap[FLAG] & P_WIN) != 0,
            "cached rule-search path does not replay to the requested rule");
}

static void TestImpossibleRuleSearchCanBeCached() {
    currentWidth = 3;
    currentHeight = 3;
    GameState start;
    start.grid.resize(9);
    GetCell(start, 0, 0).objects.push_back({TEXT_BABA});
    GetCell(start, 1, 0).objects.push_back({TEXT_IS});
    GetCell(start, 2, 0).objects.push_back({TEXT_YOU});
    GetCell(start, 1, 1).objects.push_back({BABA});
    ParseRules(start);

    Require(SolveOptimized(start, TEXT_FLAG, TEXT_WIN, 1000).empty(),
            "solver formed a rule without the required words");
    Require(SolveOptimized(start, TEXT_FLAG, TEXT_WIN, 1000).empty(),
            "cached impossible-rule result changed");
}

static void TestFormedRuleIsPhysicalAndReplayable() {
    GameState start = MakeRuleFormationLevel();
    Require((start.propertyMap[FLAG] & P_WIN) == 0, "test level unexpectedly starts with FLAG IS WIN");

    LogicSolver solver(start);
    std::string solution = solver.NextSolution();
    Require(solution != "No Logic Solution", "logic solver failed to assemble FLAG IS WIN");
    Require(solution != "Logic Solver Timeout", "logic solver timed out assembling FLAG IS WIN");

    GameState finalState = ReplayMoves(start, ExtractMoves(solution));
    Require(finalState.hasWon, "rule-formation solution does not replay to a win");
    RequireDerivedStateMatchesBoard(finalState);
}

static void TestMultipleYouObjectsReplayTogether() {
    currentWidth = 10;
    currentHeight = 6;
    GameState start;
    start.grid.resize(currentWidth * currentHeight);
    auto put = [&](int x, int y, int element) {
        GetCell(start, x, y).objects.push_back({element});
    };

    put(0, 0, TEXT_BABA); put(1, 0, TEXT_IS); put(2, 0, TEXT_YOU);
    put(0, 1, TEXT_ROCK); put(1, 1, TEXT_IS); put(2, 1, TEXT_YOU);
    put(0, 2, TEXT_FLAG); put(1, 2, TEXT_IS); put(2, 2, TEXT_WIN);
    put(1, 4, BABA);
    put(3, 4, ROCK);
    put(8, 4, FLAG);
    ParseRules(start);
    CheckWin(start);

    LogicSolver solver(start);
    std::string solution = solver.NextSolution();
    Require(solution != "No Logic Solution" && solution != "Logic Solver Timeout",
            "logic solver failed a multiple-YOU walking solution");
    GameState finalState = ReplayMoves(start, ExtractMoves(solution));
    Require(finalState.hasWon, "multiple-YOU solution does not replay with simultaneous movement");
}

static void TestBundledLevelTwoStillSolves() {
    LoadLevel(1, nullptr); // UI level 2 (levels/1.wheredoigo.txt)
    GameState start = currentState;
    LogicSolver solver(start);
    std::string solution = solver.NextSolution();
    Require(solution != "No Logic Solution" && solution != "Logic Solver Timeout",
            "logic solver regressed on bundled level 2");
    Require(solution.find("Break WALL IS STOP\n -> Form WALL IS STOP") == std::string::npos,
            "logic solver immediately rebuilt the rule it had just broken");
    GameState finalState = ReplayMoves(start, ExtractMoves(solution));
    Require(finalState.hasWon, "bundled level 2 solution does not replay to a win");
}

static void TestBundledLevelThreeStillSolves() {
    LoadLevel(2, nullptr);
    GameState start = currentState;
    LogicSolver solver(start);
    std::string solution = solver.NextSolution();
    Require(solution != "No Logic Solution" && solution != "Logic Solver Timeout",
            "logic solver regressed on bundled level 3");
    GameState finalState = ReplayMoves(start, ExtractMoves(solution));
    Require(finalState.hasWon, "bundled level 3 solution does not replay to a win");
}

static void TestVolcanoStillSolves() {
    int volcanoIndex = -1;
    for (size_t i = 0; i < levels.size(); ++i) {
        for (const auto& row : levels[i].layout) {
            if (row.find("#bim#") != std::string::npos) volcanoIndex = static_cast<int>(i);
        }
    }
    Require(volcanoIndex != -1, "could not locate the bundled Volcano level");
    LoadLevel(volcanoIndex, nullptr);
    GameState start = currentState;
    LogicSolver solver(start);
    std::string solution = solver.NextSolution();
    Require(solution != "No Logic Solution" && solution != "Logic Solver Timeout",
            "logic solver failed the bundled Volcano level");
    GameState finalState = ReplayMoves(start, ExtractMoves(solution));
    Require(finalState.hasWon, "Volcano solution does not replay to a win");
}

static void TestCancellationStopsEverySolverMode() {
    LoadLevel(1, nullptr);
    std::atomic<bool> cancelled{true};
    Require(Solve(currentState, &cancelled) == "Solver cancelled",
            "basic solver ignored cancellation");
    Require(SolveOptimized(currentState, -1, -1, 200000, &cancelled) == "Solver cancelled",
            "optimized solver ignored cancellation");
    LogicSolver logic(currentState);
    Require(logic.NextSolution(&cancelled) == "Solver cancelled",
            "logic solver ignored cancellation");
}

static void TestSolverPublishesProgressSnapshots() {
    currentWidth = 1;
    currentHeight = 1;
    GameState state;
    state.grid.resize(1);
    state.hasWon = true;

    int snapshots = 0;
    Solve(state, nullptr, [&](const GameState& preview, const SolverProgress& progress) {
        ++snapshots;
        Require(preview.grid.size() == 1, "progress callback received an invalid board");
        Require(progress.target == "WIN", "progress callback omitted its search target");
    });
    Require(snapshots > 0, "solver did not publish a progress snapshot");
}

static void TestWalkingWinSearchSkipsBlockedTargets() {
    auto runBlockedCase = [](int blockingText, int blockingProperty, const char* propertyName) {
        currentWidth = 5;
        currentHeight = 4;
        GameState state;
        state.grid.resize(currentWidth * currentHeight);
        auto put = [&](int x, int y, int element) {
            GetCell(state, x, y).objects.push_back({element});
        };

        put(0, 0, TEXT_BABA); put(1, 0, TEXT_IS); put(2, 0, TEXT_YOU);
        put(0, 1, TEXT_FLAG); put(1, 1, TEXT_IS); put(2, 1, TEXT_WIN);
        put(0, 2, TEXT_FLAG); put(1, 2, TEXT_IS); put(2, 2, blockingText);
        put(0, 3, BABA);
        put(4, 3, FLAG);
        ParseRules(state);
        CheckWin(state);

        Require((state.propertyMap[FLAG] & P_WIN) != 0, "test FLAG is not WIN");
        Require((state.propertyMap[FLAG] & blockingProperty) != 0,
                std::string("test FLAG is not ") + propertyName);

        bool attemptedWalkingWin = false;
        std::atomic<bool> cancel{false};
        LogicSolver solver(state);
        solver.NextSolution(&cancel, [&](const GameState&, const SolverProgress& progress) {
            if (progress.target == "Reach WIN") attemptedWalkingWin = true;
            if (progress.target != "Logic plan") cancel.store(true);
        });
        Require(!attemptedWalkingWin,
                std::string("walking WIN search ran for a ") + propertyName + " target");
    };

    runBlockedCase(TEXT_PUSH, P_PUSH, "PUSH");
    runBlockedCase(TEXT_STOP, P_STOP, "STOP");
}

static void TestSelfTransformationsRequireTwoWords() {
    LoadLevel(2, nullptr);
    std::map<int, int> nounCounts;
    for (const auto& cell : currentState.grid) {
        for (const auto& object : cell.objects) {
            if (IsNoun(object.element)) nounCounts[object.element]++;
        }
    }

    std::vector<Rule> potential = GetPotentialRules(currentState);
    for (const Rule& rule : potential) {
        if (rule.noun == rule.prop) {
            Require(nounCounts[rule.noun] >= 2,
                    "self-transformation was proposed with only one noun word");
        }
    }
}

static void TestTrappedSelfTransformationIsRejected() {
    int volcanoIndex = -1;
    for (size_t i = 0; i < levels.size(); ++i) {
        for (const std::string& row : levels[i].layout) {
            if (row.find("#bim#") != std::string::npos) volcanoIndex = static_cast<int>(i);
        }
    }
    Require(volcanoIndex >= 0, "could not locate Volcano for transformation test");
    LoadLevel(volcanoIndex, nullptr);
    for (const Rule& rule : GetPotentialRules(currentState)) {
        Require(rule.noun != TEXT_LAVA || rule.prop != TEXT_LAVA,
                "trapped LAVA word was treated as usable for LAVA IS LAVA");
    }
}

static GameState TestBoard(int width, int height) {
    currentWidth = width;
    currentHeight = height;
    GameState board;
    board.grid.resize(width * height);
    return board;
}

static void PutRule(GameState& board, int row, int noun, int property) {
    GetCell(board, 0, row).objects = {{noun}};
    GetCell(board, 1, row).objects = {{TEXT_IS}};
    GetCell(board, 2, row).objects = {{property}};
}

static void TestAlreadyWonWithBlockedTarget() {
    for (int property : {TEXT_STOP, TEXT_PUSH}) {
        auto board = TestBoard(3, 4);
        PutRule(board, 0, TEXT_BABA, TEXT_YOU);
        PutRule(board, 1, TEXT_BABA, TEXT_WIN);
        PutRule(board, 2, TEXT_BABA, property);
        board.grid[10].objects = {{BABA}};
        ParseRules(board);
        CheckWin(board);
        Require(board.hasWon, "expected a starting win");
        Require(ExtractMoves(LogicSolver(board).NextSolution()).empty(), "already won board required moves");
    }
}

static void TestTransformationsAndOrder() {
    auto board = TestBoard(3, 5);
    PutRule(board, 0, TEXT_ROCK, TEXT_ROCK);
    PutRule(board, 1, TEXT_ROCK, TEXT_ROCK);
    PutRule(board, 2, TEXT_ROCK, TEXT_FLAG);
    board.grid[12].objects = {{ROCK}};
    ParseRules(board);
    Require(board.transformRules.size() == 2, "duplicate transformation retained");
    board = ReplayMoves(board, "RRRRRRRR");
    Require(board.grid[12].objects.size() == 1 && board.grid[12].objects.front().element == ROCK,
            "identity rule failed to protect rock");
    PutRule(board, 0, TEXT_ROCK, TEXT_FLAG);
    PutRule(board, 1, TEXT_ROCK, TEXT_FLAG);
    board = MakeMove(board, 1, 0);
    Require(board.grid[12].objects.size() == 1 && board.grid[12].objects.front().element == FLAG,
            "duplicate transform spawned extra objects");
    board.grid[0].objects.push_back({BABA});
    auto hash = SerializeState(board);
    Require(board.grid[0].objects.front().element == TEXT_ROCK, "hash reordered stack");
    std::reverse(board.grid[0].objects.begin(), board.grid[0].objects.end());
    Require(SerializeState(board) != hash, "hash discarded meaningful stack order");
}

static void TestSecondPlayerCanPush() {
    auto board = TestBoard(7, 6);
    PutRule(board, 0, TEXT_BABA, TEXT_YOU);
    PutRule(board, 1, TEXT_FLAG, TEXT_WIN);
    PutRule(board, 2, TEXT_ROCK, TEXT_PUSH);
    PutRule(board, 3, TEXT_WALL, TEXT_STOP);
    GetCell(board, 0, 4).objects = {{BABA}};
    GetCell(board, 1, 4).objects = {{WALL}};
    GetCell(board, 0, 5).objects = {{WALL}};
    GetCell(board, 2, 5).objects = {{BABA}};
    GetCell(board, 4, 5).objects = {{ROCK}};
    GetCell(board, 5, 5).objects = {{FLAG}};
    ParseRules(board);
    auto moves = SolveOptimized(board, -1, -1, 1000);
    Require(ReplayMoves(board, moves).hasWon, "second YOU could not push to win");
}

static void TestLocks() {
    for (int noun : {JELLY, CRAB, COG}) {
        int word = GetElementDef(noun).associatedId;
        Require(TextToElement(word)==noun && ElementFromString("TEXT_"+GetElementName(noun))==word,
                "campaign noun registration failed");
    }
    for (int property : {TEXT_OPEN, TEXT_SHUT}) {
        auto board = TestBoard(5,6);
        PutRule(board,0,TEXT_BABA,TEXT_YOU);
        PutRule(board,1,TEXT_JELLY,TEXT_PUSH);
        PutRule(board,2,TEXT_JELLY,property);
        PutRule(board,3,TEXT_CRAB,property == TEXT_OPEN ? TEXT_SHUT : TEXT_OPEN);
        PutRule(board,4,TEXT_CRAB,TEXT_STOP);
        board.grid[25].objects = {{BABA}};
        board.grid[26].objects = {{JELLY}};
        board.grid[27].objects = {{CRAB},{COG}};
        ParseRules(board);
        std::vector<CollisionEvent> events;
        auto next = MakeMove(board,1,0,&events);
        Require(events.size()==1 && events.front().unlock && events.front().cell==27 &&
                next.grid[26].objects.size()==1 && next.grid[26].objects.front().element==BABA &&
                next.grid[27].objects.size()==1 && next.grid[27].objects.front().element==COG,
                "unlock failed or destroyed a bystander");
        PutRule(board,4,TEXT_CRAB,TEXT_PUSH);
        ParseRules(board);
        Require(ReplayMoves(board,"R").grid[27].objects.size()==1, "matching PUSH object escaped");
        PutRule(board,4,TEXT_CRAB,TEXT_STOP);
        PutRule(board,2,TEXT_JELLY,TEXT_WIN);
        ParseRules(board);
        Require(SerializeState(MakeMove(board,1,0))==SerializeState(board), "wrong key bypassed STOP");
        PutRule(board,2,TEXT_BABA,property);
        board.grid[26].objects.clear();
        PutRule(board,4,TEXT_CRAB,TEXT_WIN);
        ParseRules(board);
        Require(!GetReachableCells(board,{{0,5}})[27], "fatal unlock treated as walking");
        Require(FindPlayerPos(ReplayMoves(board,"RR")).first < 0, "YOU survived unlocking");
        PutRule(board,4,TEXT_CRAB,property);
        ParseRules(board);
        ProcessInteractions(board);
        Require(board.grid[27].objects.size()==1 && board.grid[27].objects.front().element==COG,
                "OPEN and SHUT on the same object");
    }
}

static void TestSinkEventsAndTargets() {
    auto board = TestBoard(5, 4);
    PutRule(board, 0, TEXT_BABA, TEXT_YOU);
    PutRule(board, 1, TEXT_ROCK, TEXT_PUSH);
    PutRule(board, 2, TEXT_WATER, TEXT_SINK);
    board.grid[15].objects = {{BABA}};
    board.grid[16].objects = {{ROCK}};
    board.grid[17].objects = {{WATER}};
    board.grid[19].objects = {{WATER}};
    ParseRules(board);
    std::vector<CollisionEvent> events;
    MakeMove(board, 1, 0, &events);
    Require(events.size() == 1 && events[0].cell == 17 && events[0].first == WATER &&
            events[0].second == ROCK, "wrong sink collision reported");
    PutRule(board, 2, TEXT_ROCK, TEXT_SINK);
    board.grid[17].objects = {{ROCK}};
    ParseRules(board);
    LogicSolver(board).NextSolution(nullptr, [](const GameState&, const SolverProgress& p) {
        Require(p.target.find("Push ROCK into ROCK") == std::string::npos, "impossible sink target");
    });
}

static void TestDeferredRulesResume() {
    GameState board = MakeRuleFormationLevel();
    // FLAG IS WIN can be formed but there is no flag. The fixed YOU
    // rule and the three available words leave no follow-up action.
    GetCell(board, 6, 1).objects.clear();
    GetCell(board, 1, 7).objects.clear();
    GetCell(board, 2, 7).objects.clear();
    GetCell(board, 3, 7).objects.clear();
    PutRule(board, 7, TEXT_BABA, TEXT_YOU);
    ParseRules(board);
    const auto original = SerializeState(board);
    bool formed = false, resumed = false;
    std::atomic<bool> cancel{false};
    LogicSolver(board).NextSolution(&cancel, [&](const GameState& state, const SolverProgress& p) {
        if (p.target == "Reach WIN") throw std::runtime_error("walked to a nonexistent flag");
        if (p.target != "Logic plan") return;
        if (state.propertyMap[FLAG] & P_WIN) formed = true;
        if (formed && SerializeState(state) == original) {
            resumed = true;
            cancel.store(true);
        }
    });
    Require(resumed, "dead-end rule lost the original alternatives");
}

static void TestUnevenLevelRows() {
    levels.push_back({{{'B', "BABA"}}, {"B.", "B", "...B"}});
    LoadLevel(static_cast<int>(levels.size()) - 1, nullptr);
    levels.pop_back();
    Require(currentWidth == 4 && GetCell(currentState, 3, 1).objects.empty() &&
            GetCell(currentState, 3, 2).objects.size() == 1, "uneven rows lost data");
    LoadLevel(0, nullptr);
}

static void TestCleanupSafety() {
    auto board = TestBoard(6, 4);
    PutRule(board, 0, TEXT_BABA, TEXT_YOU);
    PutRule(board, 1, TEXT_FLAG, TEXT_WIN);
    GetCell(board, 1, 3).objects = {{BABA}};
    GetCell(board, 4, 3).objects = {{FLAG}};
    ParseRules(board);
    Require(CleanSolution(board, "UDRRR") == "RRR", "walking detour was retained");
    Require(CleanSolution(board, "UDRR") == "UDRR", "cleanup modified a nonwinning path");
    GetCell(board, 5, 2).objects = {{BABA}};
    Require(CleanSolution(board, "UDRRR") == "UDRRR", "cleanup changed simultaneous inputs");
}

static void TestWallsOfGoldSmall() {
    int idx = -1;
    for (size_t i = 0; i < levels.size(); ++i) {
        const auto& rows = levels[i].layout;
        if (rows.size() == 15 && rows[2].find("WbiyW") != std::string::npos) idx = int(i);
    }
    Require(idx >= 0, "missing Walls of Gold Small");
    LoadLevel(idx, nullptr);
    const std::string detour =
        "RDRRRRDRRRUUUUURUULRDDLLUURRDLDLURDDDDDLDLLUUUUUUUUUUULURRRR"
        "LLLDDDDRDDRDDDDDLDLUUUUUUUUUULUURRRRURRDLLLLULLDDDRULUURRRRLLLLDRRRR";
    auto cleaned = CleanSolution(currentState, detour);
    auto original = ReplayMoves(currentState, detour);
    auto shorter = ReplayMoves(currentState, cleaned);
    Require(cleaned.size() + 8 <= detour.size() && shorter.hasWon &&
            SerializeState(original) == SerializeState(shorter), "failed to remove ROCK detour");
    std::cout << "Original replay cleaned to " << cleaned.size() << " moves\n";
    std::atomic<bool> stopped{true};
    Require(CleanSolution(currentState, detour, &stopped) == detour, "cleanup ignored cancellation");
    std::atomic<bool> cancel{false};
    int checks = 0;
    auto result = LogicSolver(currentState).NextSolution(&cancel, [&](const GameState&, const SolverProgress&) {
        if (++checks > 15000) cancel = true;
    });
    const auto moves = ExtractMoves(result);
    auto end = ReplayMoves(currentState, moves);
    Require(end.hasWon && (end.propertyMap[ROCK] & P_YOU) && (end.propertyMap[ROCK] & P_WIN),
            "Walls of Gold Small failed to combine ROCK IS YOU with ROCK IS WIN");
    auto has = [&](int x, int y, int word) {
        const auto& objects = GetCell(end, x, y).objects;
        return !objects.empty() && objects.front().element == word;
    };
    Require(has(19,4,TEXT_ROCK) && has(19,5,TEXT_IS) && has(19,6,TEXT_WIN)
            && has(20,4,TEXT_IS) && has(21,4,TEXT_PUSH), "expected shared ROCK anchor");
    std::cout << "Walls of Gold Small solved in " << moves.size() << " moves\n";
}

static void TestWallsOfGold() {
    int index = -1;
    for (size_t i=0; i<levels.size(); ++i) {
        const auto& rows = levels[i].layout;
        if (rows.size()==18 && rows[2].find("WbiyW") != std::string::npos) index=int(i);
    }
    Require(index >= 0, "missing regular Walls of Gold");
    LoadLevel(index,nullptr);
    std::atomic<bool> cancel{false};
    int checks=0;
    auto result = LogicSolver(currentState).NextSolution(&cancel,[&](const GameState&,const SolverProgress&){
        if (++checks > 5000) cancel=true;
    });
    Require(!cancel.load(), "regular Walls of Gold exhausted its search budget");
    Require(result.find("Form WALL IS ROCK") < result.find("Open corridor through ROCK") &&
            result.find("Open corridor through ROCK") != std::string::npos,
            "expected barrier conversion followed by corridor clearing");
    auto moves = ExtractMoves(result);
    auto end = ReplayMoves(currentState, moves);
    Require(end.hasWon && (end.propertyMap[ROCK] & P_YOU) && (end.propertyMap[ROCK] & P_WIN),
            "regular Walls of Gold replay failed");
    std::cout << "Walls of Gold solved in " << moves.size() << " moves\n";
}

static void TestCompoundRules() {
    currentWidth = 1;
    currentHeight = 7;
    GameState board;
    board.grid.resize(7);
    int words[] = {TEXT_ICE, TEXT_AND, TEXT_KEKE, TEXT_IS, TEXT_YOU, TEXT_AND, TEXT_WIN};
    board.grid[0].objects.push_back({ROCK});
    for (int i=0; i<7; ++i) board.grid[i].objects.push_back({words[i]});
    ParseRules(board);
    for (int noun : {ICE, KEKE}) {
        Require(HasProp(board,noun,P_YOU) && HasProp(board,noun,P_WIN), "AND did not distribute");
        Require(!HasProp(board,noun,P_PUSH), "ordinary object treated as text");
    }
    board.grid[1].objects.clear();
    board.grid[5].objects.clear();
    ParseRules(board);
    Require(!HasProp(board,ICE,P_YOU) && HasProp(board,KEKE,P_YOU) &&
            !HasProp(board,KEKE,P_WIN), "broken AND still active");
}

static void TestRegisteredNouns() {
    int robot=RegisterNoun("ROBOT"), pipe=RegisterNoun("PIPE");
    int robotWord=ElementFromString("TEXT_ROBOT"), pipeWord=ElementFromString("TEXT_PIPE");
    Require(robot && pipe && robot!=pipe && TextToElement(robotWord)==robot &&
            TextToElement(pipeWord)==pipe, "bad imported noun pair");
    Require(!RegisterNoun("ALL") && !RegisterNoun("EMPTY") && !RegisterNoun("TEXT") &&
            !RegisterNoun("WIN"), "special word registered as an ordinary noun");
    auto board=TestBoard(4,4);
    PutRule(board,0,robotWord,TEXT_YOU);
    PutRule(board,1,pipeWord,TEXT_WIN);
    board.grid[12].objects={{robot}};
    board.grid[14].objects={{pipe}};
    ParseRules(board);
    Require(HasProp(board,robot,P_YOU) && HasProp(board,robotWord,P_PUSH) &&
            !HasProp(board,robot,P_PUSH), "imported object properties");
    auto moves=ExtractMoves(LogicSolver(board).NextSolution());
    Require(ReplayMoves(board,moves).hasWon,"imported nouns did not solve");
    PutRule(board,2,robotWord,pipeWord);
    ParseRules(board);
    ProcessTransformations(board);
    Require(board.grid[12].objects.front().element==pipe,"imported transformation failed");
    auto hash=SerializeState(board);
    board.grid[12].objects.front().element=pipe+256;
    Require(hash!=SerializeState(board),"high element ID bits were discarded");
}

static void TestCampaign(const char* root) {
    auto entries = ReadCampaign(root);
    int pairs=0;
    for (int i=1;i<TEXT_BABA;++i) {
        auto& obj=GetElementDef(i);
        if (obj.type!=TYPE_OBJECT) continue;
        ++pairs;
        Require(TextToElement(ElementFromString("TEXT_"+obj.name))==i, "missing noun word");
    }
    std::cout << pairs << " registered noun pairs\n";
    Require(pairs>=170 && ElementFromString("VIOLET") && ElementFromString("ANNI"),
            "missing editor or level-specific noun pairs");
    int supported = 0;
    bool intro = false, volcano = false, walls = false, yard = false;
    int lockReplays = 0;
    bool lockedIn = false, turns = false;
    for (auto& entry : entries) {
        if (!entry.reason.empty()) continue;
        ++supported;
        std::cout << entry.world << " " << entry.number << " " << entry.board.title << '\n';
        levels.push_back(entry.board);
        LoadLevel(static_cast<int>(levels.size())-1, nullptr);
        RequireDerivedStateMatchesBoard(currentState);
        if (entry.id == "90level") volcano = HasProp(currentState, LAVA, P_HOT);
        if (entry.id == "6level") {
            const auto& colors = entry.board.colors;
            Require(colors.at(WALL).normal == RGB(41,49,65) &&
                    colors.at(GRASS).normal == RGB(48,56,36) &&
                    colors.at(TEXT_GRASS).normal == RGB(75,92,28) &&
                    colors.at(TEXT_GRASS).active == RGB(165,177,63),
                    "Grass Yard palette mismatch");
            auto count = [](const auto& tiles, int element) {
                return std::count_if(tiles.begin(), tiles.end(),
                    [element](auto tile) { return tile.second == element; });
            };
            yard = count(entry.board.scenery, WALL) == 44 &&
                   count(entry.board.objects, GRASS) == 15 &&
                   count(entry.board.objects, TEXT_GRASS) == 1;
        }
        if (entry.id == "56level")
            walls = HasProp(currentState, WALL, P_STOP) && HasProp(currentState, ICE, P_STOP);
        const bool lockPuzzle = entry.id == "209level" || entry.id == "15level" || entry.id == "166level";
        if (entry.id == "0level" || entry.id == "90level" || entry.id == "56level" ||
            entry.id == "8level" || entry.id == "212level" || lockPuzzle) {
            if (entry.id == "0level") {
                intro = currentWidth == 33 && currentHeight == 18 && HasProp(currentState, BABA, P_YOU);
            }
            auto start = currentState;
            std::atomic<bool> cancel{false};
            int checks = 0;
            int budget = entry.id == "8level" ? 1000 :
                         (lockPuzzle || entry.id == "212level" ? 5000 : 100000);
            auto result = LogicSolver(start).NextSolution(&cancel,
                [&](const GameState&, const SolverProgress&) { if (++checks > budget) cancel = true; });
            Require(!cancel, entry.board.title + " exceeded its search budget");
            auto moves = ExtractMoves(result);
            Require(ReplayMoves(start, moves).hasWon, "imported campaign replay failed");
            if (lockPuzzle) ++lockReplays;
            if (entry.id == "8level") lockedIn = true;
            if (entry.id == "212level") turns = true;
            std::cout << "Winning replay: " << moves.size() << " moves\n";
        }
    }
    std::cout << supported << " playable of " << entries.size() << '\n';
    Require(supported >= 35, "expected campaign vocabulary coverage");
    Require(lockReplays == 3, "missing Lock, Novice Locksmith or Burglary replay");
    Require(lockedIn, "missing Locked In replay");
    Require(turns, "missing Turns replay");
    Require(yard, "Grass Yard scenery or grass tiles missing");
    Require(intro && volcano && walls, "campaign compatibility check failed");
}

int main(int argc, char** argv) {
    try {
        InitLevels();
        // Campaign replays use the installed level data.
        if (argc == 3 && std::string(argv[1]) == "campaign") {
            TestCampaign(argv[2]);
            return 0;
        }
        if (argc > 1 && std::string(argv[1]) == "regular") { TestWallsOfGold(); return 0; }
        if (argc > 1 && std::string(argv[1]) == "gold") { TestWallsOfGoldSmall(); return 0; }
        Require(!levels.empty(), "no levels were loaded; run tests from the project directory");
        if (argc > 1 && std::string(argv[1]) == "volcano") {
            TestVolcanoStillSolves();
            std::cout << "Volcano regression passed\n";
            return 0;
        }
        if (argc > 1 && std::string(argv[1]) == "progress") {
            TestSolverPublishesProgressSnapshots();
            std::cout << "Progress callback regression passed\n";
            return 0;
        }
        if (argc > 1 && std::string(argv[1]) == "level3") {
            TestBundledLevelThreeStillSolves();
            std::cout << "Level 3 regression passed\n";
            return 0;
        }
        TestEveryGeneratedStateCanBeReparsed();
        TestLogicSolutionReplaysToAWin();
        TestReverseRuleSearchAndCacheReplay();
        TestImpossibleRuleSearchCanBeCached();
        TestFormedRuleIsPhysicalAndReplayable();
        TestMultipleYouObjectsReplayTogether();
        TestBundledLevelTwoStillSolves();
        TestBundledLevelThreeStillSolves();
        TestVolcanoStillSolves();
        TestCancellationStopsEverySolverMode();
        TestSolverPublishesProgressSnapshots();
        TestWalkingWinSearchSkipsBlockedTargets();
        TestSelfTransformationsRequireTwoWords();
        TestTrappedSelfTransformationIsRejected();
        TestAlreadyWonWithBlockedTarget();
        TestTransformationsAndOrder();
        TestSecondPlayerCanPush();
        TestSinkEventsAndTargets();
        TestLocks();
        TestDeferredRulesResume();
        TestUnevenLevelRows();
        TestCleanupSafety();
        TestWallsOfGoldSmall();
        TestWallsOfGold();
        TestCompoundRules();
        TestRegisteredNouns();
        std::cout << "solver tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "solver tests failed: " << error.what() << '\n';
        return 1;
    }
}
