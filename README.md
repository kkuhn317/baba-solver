# Baba solver

## Loading the Steam campaign

The solver reads object and noun-word pairs from the installed game's
`Data/Editor/editor_objectlist.lua` and per-level tile names. This does
not enable special mechanics such as SELECT, ALL, TEXT, or EMPTY.
In the editor press **F3** to choose an object or its word by name.
The text save format assigns characters per board, so different levels
can reuse the same symbol for different nouns.

Press **F2** in play mode and pick a puzzle under **Playable levels** or
browse by world. The world menus also show unavailable puzzles. Select one
to see the missing words or file error. After choosing a puzzle, Page Up
and Page Down cycle through local levels and the playable campaign set.
Press **L** to run the logic solver.

The reader looks in `C:\Program Files (x86)\Steam\steamapps\common\Baba Is You`.
For a different library, select **Choose installation** and open the game's
`Data\values.lua`. The reader uses the 64-bit zlib DLL installed with Git
for Windows at `C:\Program Files\Git\mingw64\bin\zlib1.dll`.
It reads the base campaign in memory and leaves the installation untouched.

Compatibility is based on the words found on each board. The reader displays
known objects with no matching word as background scenery outside the solver
state, reads level colors from the installed PNG palettes and tile overrides,
strips the map border and preserves stacked
pieces. The engine reads AND lists of subjects and predicates. The logic
solver still plans new rules primarily as three-word sentences. A playable
rating does not guarantee a solution or identical behavior in the Steam game.

After `build test`, run the optional installation check from Command Prompt
to verify loading and winning replays for the intro, Volcano, Lock, Novice
Locksmith, Locked In, Turns, Burglary and Walls of Gold.

```bat
build\msvc\solver_tests.exe campaign "C:\Program Files (x86)\Steam\steamapps\common\Baba Is You"
```

## Testing the campaign

Press **F2** and choose **Test all playable levels (10s each)**. A separate
process runs the logic solver and opens `campaign-results.html` in your
browser. The report updates during the run. Press **Ctrl+C** in the test
console to stop and keep partial results. Each new run replaces the report.

To change the per-level budget, run `campaign_runner.exe 30` for 30 seconds
per puzzle. An optional second argument specifies the installation folder.
The command writes the report in the current directory. Append `--show`
after the folder to open it automatically.

The default is up to six CPU workers. Each puzzle runs in its own process.
Use `campaign_runner.exe 10 --workers 4 --show` to change the limit or
`--workers 1` for sequential testing. The runner checks free RAM and
remaining system commit before adding workers. It reserves 1.5 GiB of RAM
and 768 MiB of commit when estimating capacity, with a minimum of one
worker. Windows caps each worker at 1.5 GiB of committed memory and the
whole group at the starting budget (minimum 256 MiB). Allocation failures
or crashes can produce an Error tile. Time limits use elapsed time, so busy
machines can get different results at different worker counts.

Select a tile to inspect the plan and moves or the reason it was skipped.
**Solved** requires a winning replay in this engine. **Unsolved** means
the logic search exhausted its options. **Timeout** means the time budget
or solver search limit was reached. Neither proves a puzzle impossible.
The timer requests cancellation, so cleanup may take extra time.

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
| Clearing barriers, moving obstacles or neutralizing hazards | `corridors.cpp`, `board_actions.cpp`, `hazards.cpp`, `unlock.cpp` |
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
