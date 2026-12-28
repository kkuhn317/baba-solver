cmake_minimum_required(VERSION 3.16)
project(BabaSolver LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(baba_core STATIC
    game.cpp
    movement.cpp
    definitions.cpp
    engine/interactions.cpp
    engine/levels.cpp
    engine/campaign.cpp
    engine/rules.cpp
    solver/basic_search.cpp
    solver/board_actions.cpp
    solver/cross_rules.cpp
    solver/hazards.cpp
    solver/unlock.cpp
    solver/heuristics.cpp
    solver/logic.cpp
    solver/cleanup.cpp
    solver/corridors.cpp
    solver/pathfinding.cpp
    solver/placement_search.cpp
    solver/push_search.cpp
    solver/resources.cpp
    solver/rule_changes.cpp
    solver/rule_transition.cpp
    solver/rules.cpp
    solver/transitions.cpp
)
target_link_libraries(baba_core PUBLIC user32 gdi32 gdiplus)

add_library(baba_ui STATIC
    ui/editor.cpp
    ui/playback.cpp
    ui/rendering.cpp
    ui/solver_controller.cpp
    ui/window.cpp
    ui/campaign_menu.cpp
)
target_link_libraries(baba_ui PUBLIC baba_core comdlg32 shell32)

add_executable(main WIN32 main.cpp)
target_link_libraries(main PRIVATE baba_ui)
add_executable(campaign_runner tests/campaign_runner.cpp)
target_link_libraries(campaign_runner PRIVATE baba_core shell32)
add_dependencies(main campaign_runner)

enable_testing()
add_executable(solver_tests EXCLUDE_FROM_ALL tests/solver_tests.cpp)
target_link_libraries(solver_tests PRIVATE baba_core)
add_executable(playback_tests EXCLUDE_FROM_ALL tests/playback_tests.cpp)
target_link_libraries(playback_tests PRIVATE baba_ui)
foreach(test_name solver_tests playback_tests)
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endforeach()
