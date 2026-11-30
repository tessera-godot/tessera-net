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

# The header goes in the build folder (a relative CPP is read from there). The script goes in the folder of the Godot
# project, next to this file, and is kept in the repository: it is written again when the schema changes, and left
# alone when it does not.
tessera_schema_generate(snake_schema
                        SCHEMA schema.json
                        CPP generated/snake_schema.hpp
                        NAMESPACE snake::schema
                        GDSCRIPT godot/snake_schema.gd
                        CLASS SnakeSchema)
