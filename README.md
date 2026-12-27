# Baba solver

## Finding the code

Start with [solver/logic.cpp](solver/logic.cpp). `NextSolution` takes a board
from the queue, checks for a walking win, and calls `Expansion::Run` to try
strategies in priority order. The solver keeps pending and deferred plans
between solutions. An [Expansion](solver/expansion.h) holds the analysis
for just one board.

| What you want to change | Files under `solver/` |
| --- | --- |
| Available words, active rules and resource checks | `rules.cpp`, `resources.cpp` |
| Breaking, forming, swapping and intersecting rules | `rule_changes.cpp`, `cross_rules.cpp` |
| Testing a proposed rule change and queuing the result | `rule_transition.cpp` |
| Clearing barriers, moving obstacles or neutralizing hazards | `corridors.cpp`, `board_actions.cpp`, `hazards.cpp` |
| Choosing pushes and estimating distances | `push_search.cpp`, `placement_search.cpp`, `heuristics.cpp` |
| Walking, reachability and move replay | `pathfinding.cpp`, `transitions.cpp` |
| Removing detours from a winning logic replay | `cleanup.cpp` |
| Basic breadth-first search | `basic_search.cpp` |

The game engine applies inputs in `game.cpp` through `MakeMove`.
`movement.cpp` handles movement and chain pushes. The files under `engine/`
handle level loading, rules, transformations, interactions and victory.
`main.cpp` starts the app. `ui/window.cpp` routes Windows messages to rendering, editor, background solver
and playback code under `ui/`.

## Build and test on Windows

Install Visual Studio with **Desktop development with C++**, including
the C++ CMake tools for Windows. From the project folder in Command Prompt:

```bat
build
main.exe
```

Use `build test` to build the game and run both the solver and Windows
playback tests. In PowerShell, use `.\build.bat` or `.\build.bat test`.
Close the running game before rebuilding so Windows can replace `main.exe`.

The script finds the x64 Visual Studio tools, then uses CMake and Ninja
to build in `build/msvc`. It copies the game to the project folder so
it can find `levels/`. Each .cpp compiles separately. Add new source files
to the appropriate target in CMakeLists.txt. The playback test links the
same UI library as the game.

For MinGW with CMake and Ninja on PATH, use a separate build directory:

```bat
cmake -S . -B build/mingw -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release
cmake --build build/mingw --target solver_tests
build\mingw\solver_tests.exe
```
