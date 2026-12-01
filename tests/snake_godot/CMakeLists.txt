# SPDX-License-Identifier: Apache-2.0
# The Godot project of the snake example, checked in a headless Godot: that its schema is the one of the server, that
# the numbers it copied from the rules are the rules' own, and that its plain functions work. It uses the library and
# the .gdextension file that the build of the extension makes, and the helpers of the runner of the extension.
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(SNAKE_GODOT_DIR ${PROJECT_SOURCE_DIR}/examples/snake)
add_test(NAME tessera_snake_godot
         COMMAND ${Python3_EXECUTABLE} -I ${SNAKE_GODOT_DIR}/tests/godot/run_snake_godot.py schema
                 "${TESSERA_EXTENSION_GODOT}" ${SNAKE_GODOT_DIR}/godot
                 "${CMAKE_BINARY_DIR}/extension/tessera_net.gdextension" "$<TARGET_FILE:tessera_net_godot>"
                 "$<TARGET_FILE:tessera_schema>" ${SNAKE_GODOT_DIR}/schema.json ${SNAKE_GODOT_DIR}/rules/rules.hpp
                 "${CMAKE_BINARY_DIR}/snake_godot/$<CONFIG>")
set_tests_properties(tessera_snake_godot PROPERTIES TIMEOUT 240)
