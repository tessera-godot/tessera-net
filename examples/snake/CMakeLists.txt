# SPDX-License-Identifier: Apache-2.0
# A multiplayer snake game server, written from the guide "Describe your entities once": the entities are described in
# schema.json, and the C++ and the GDScript come from it while the project is built. Only the lines that bring in this
# repository and call tessera_schema_generate are about the schema; the rest is the game.
cmake_minimum_required(VERSION 3.21)
project(snake_example LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

option(SNAKE_WITH_ENET "Also build snake_server and snake_terminal, which use real sockets (needs ENet: the first configure fetches it)" OFF)

# This repository, as a folder of the project: nothing is downloaded. Here it is two folders up; in your project it is
# wherever you put it (a git submodule, for example).
set(TESSERA_NET_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "The folder of the tessera-net repository")
# The schema tool has to be built for the function below to exist, and the game uses the server library.
set(TESSERA_BUILD_SERVER ON CACHE BOOL "" FORCE)
if(SNAKE_WITH_ENET)
    set(TESSERA_BUILD_ENET ON CACHE BOOL "" FORCE)
endif()
add_subdirectory("${TESSERA_NET_DIR}" tessera-net)

# This repository builds its own code with the sanitizers when TESSERA_SANITIZE says so, and the code of the game has
# to be built with the same ones to link with it.
if(TESSERA_SANITIZE)
    add_compile_options(-fsanitize=${TESSERA_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=${TESSERA_SANITIZE})
endif()

# The header goes in the build folder (a relative CPP is read from there). The script goes in the folder of the Godot
# project, next to this file, and is kept in the repository: it is written again when the schema changes, and left
# alone when it does not.
tessera_schema_generate(snake_schema
                        SCHEMA schema.json
                        CPP generated/snake_schema.hpp
                        NAMESPACE snake::schema
                        GDSCRIPT godot/snake_schema.gd
                        CLASS SnakeSchema)

# Warnings for the code of the game.
function(snake_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# The rules of the game: plain C++, no network and no clock.
add_library(snake_rules STATIC
            rules/rng.cpp
            rules/rules.cpp
            rules/world.cpp)
target_include_directories(snake_rules PUBLIC ${CMAKE_CURRENT_LIST_DIR})
snake_warnings(snake_rules)

# The tests use the small test framework and the guard against dialogs of this repository's tests folder.
set(SNAKE_TEST_SUPPORT ${TESSERA_NET_DIR}/tests/test_main.cpp ${TESSERA_NET_DIR}/tests/server/server_test_guard.cpp)

add_executable(snake_rules_tests
               tests/test_rules_config.cpp
               tests/test_rules_growth.cpp
               tests/test_rules_input.cpp
               tests/test_rules_name.cpp
               tests/test_rules_rng.cpp
               tests/test_world_collisions.cpp
               tests/test_world_death.cpp
               tests/test_world_dropped_food.cpp
               tests/test_world_eating.cpp
               tests/test_world_food.cpp
               tests/test_world_food_cap.cpp
               tests/test_world_growth.cpp
               tests/test_world_players.cpp
               tests/test_world_scale.cpp
               ${SNAKE_TEST_SUPPORT})
target_include_directories(snake_rules_tests PRIVATE ${TESSERA_NET_DIR}/tests)
target_link_libraries(snake_rules_tests PRIVATE snake_rules)
snake_warnings(snake_rules_tests)
add_test(NAME snake_rules_tests COMMAND snake_rules_tests)

# The game for the server: the rules, the entities that follow them, and what the replication layer needs to know.
add_library(snake_game STATIC
            server/game.cpp
            server/tick_pace.cpp)
target_include_directories(snake_game PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(snake_game PUBLIC snake_rules snake_schema tessera_server)
snake_warnings(snake_game)

# The server tests: the game on a simulated network, with simulated players.
add_executable(snake_server_tests
               tests/test_game_ack.cpp
               tests/test_game_basics.cpp
               tests/test_game_blips.cpp
               tests/test_game_cycles.cpp
               tests/test_game_dropped_food.cpp
               tests/test_game_view.cpp
               tests/test_tick_pace.cpp
               ${SNAKE_TEST_SUPPORT})
target_include_directories(snake_server_tests PRIVATE ${TESSERA_NET_DIR}/tests)
target_link_libraries(snake_server_tests PRIVATE snake_game)
snake_warnings(snake_server_tests)
add_test(NAME snake_server_tests COMMAND snake_server_tests)

# A program that plays the game with bots and says how long a tick takes and how much is sent. It is not a test, but
# a short run of it is registered, so that it keeps working.
add_executable(snake_measure measure/measure.cpp)
target_include_directories(snake_measure PRIVATE ${CMAKE_CURRENT_LIST_DIR}/tests)
target_link_libraries(snake_measure PRIVATE snake_game)
snake_warnings(snake_measure)
add_test(NAME snake_measure_smoke COMMAND snake_measure --players=8 --ticks=60 --warmup=10)

# A server on a real port and a client for the terminal, only when ENet is wanted.
if(SNAKE_WITH_ENET)
    add_executable(snake_server server/main.cpp server/stop_signals.cpp)
    target_link_libraries(snake_server PRIVATE snake_game tessera_net_enet)
    snake_warnings(snake_server)
    add_executable(snake_terminal client/terminal.cpp)
    target_link_libraries(snake_terminal PRIVATE snake_rules snake_schema tessera_net_enet)
    snake_warnings(snake_terminal)

    # A test that runs the server and sends it a stop signal (SIGTERM on Linux, Ctrl+Break on Windows): it has to leave
    # with code 0 within a few seconds. A server that ignores the signal still ends by itself, a little later. It is a
    # Python script, so a machine without Python builds the server and skips the test.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME snake_server_stops_on_signal
                 COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_LIST_DIR}/tests/run_snake_stop.py $<TARGET_FILE:snake_server>)
        set_tests_properties(snake_server_stops_on_signal PROPERTIES TIMEOUT 60)
    else()
        message(STATUS "Python 3 was not found: the test that stops snake_server with a signal is not registered")
    endif()

    # A test that plays the game: the Godot client in a headless Godot, against snake_server. It needs a Godot that
    # can run without a window and the folder where this repository's extension was built (its library and its
    # .gdextension file), so it is registered only when both are given.
    set(SNAKE_GODOT "" CACHE FILEPATH "A Godot executable: with SNAKE_EXTENSION_BUILD, registers a test that plays the client against the server")
    set(SNAKE_EXTENSION_BUILD "" CACHE PATH "The extension folder of a build of this repository, for example build/windows-msvc-extension-debug/extension")
    if(SNAKE_GODOT AND SNAKE_EXTENSION_BUILD)
        file(GLOB SNAKE_EXTENSION_LIBRARIES "${SNAKE_EXTENSION_BUILD}/lib/libtessera_net.*.dll"
                  "${SNAKE_EXTENSION_BUILD}/lib/libtessera_net.*.so")
        if(EXISTS "${SNAKE_GODOT}" AND EXISTS "${SNAKE_EXTENSION_BUILD}/tessera_net.gdextension" AND SNAKE_EXTENSION_LIBRARIES)
            list(GET SNAKE_EXTENSION_LIBRARIES 0 SNAKE_EXTENSION_LIBRARY)
            find_package(Python3 REQUIRED COMPONENTS Interpreter)
            add_test(NAME snake_godot_play
                     COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_LIST_DIR}/tests/godot/run_snake_godot.py play
                             "${SNAKE_GODOT}" ${CMAKE_CURRENT_LIST_DIR}/godot
                             "${SNAKE_EXTENSION_BUILD}/tessera_net.gdextension" "${SNAKE_EXTENSION_LIBRARY}"
                             $<TARGET_FILE:snake_server> "${CMAKE_BINARY_DIR}/snake_godot_play")
            set_tests_properties(snake_godot_play PROPERTIES TIMEOUT 240
                                 ENVIRONMENT "TESSERA_EXTENSION_TESTS=${TESSERA_NET_DIR}/extension/tests")
        else()
            message(STATUS "SNAKE_GODOT and SNAKE_EXTENSION_BUILD are set, but the executable, the library or the .gdextension file is missing: the test that plays the client is not registered")
        endif()
    endif()
endif()
