# SPDX-License-Identifier: Apache-2.0
# What the tests that build an example as a project of its own have in common (check_project.cmake and
# check_snake_project.cmake include this file).

# Runs a command and stops with a message that says which step it was, what was run and what it printed, when its
# exit code is not `expected`. Leaves the exit code and the output in STEP_CODE and STEP_OUTPUT.
function(run_step description expected)
    execute_process(COMMAND ${ARGN}
                    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    set(STEP_CODE "${code}" PARENT_SCOPE)
    set(STEP_OUTPUT "${out}${err}" PARENT_SCOPE)
    if(NOT code EQUAL expected)
        string(REPLACE ";" " " shown "${ARGN}")
        message(FATAL_ERROR "Step \"${description}\" failed: expected exit code ${expected}, got ${code}.\n"
                            "Command: ${shown}\nOutput:\n${out}${err}")
    endif()
endfunction()

# Puts in the variable `out` the arguments that configure the example in `project`, with the build in `build`: the
# same generator, platform and compiler as the build that runs the test, so that the project is built with what is
# known to work here (CXXFLAGS and the like come from the environment on their own). Needs REPO, GENERATOR and
# CONFIG, and uses PLATFORM, CXX, CMAKE_GENERATOR_TOOLSET, CMAKE_GENERATOR_INSTANCE and CMAKE_MAKE_PROGRAM when they
# were given.
function(project_configure_arguments out project build)
    set(configure -S "${project}" -B "${build}" -G "${GENERATOR}" -DTESSERA_NET_DIR=${REPO})
    if(NOT "${PLATFORM}" STREQUAL "")
        list(APPEND configure -A "${PLATFORM}")
    endif()
    # What picks the toolset and the program that builds is passed on too, when it was given.
    foreach(setting CMAKE_GENERATOR_TOOLSET CMAKE_GENERATOR_INSTANCE CMAKE_MAKE_PROGRAM)
        if(NOT "${${setting}}" STREQUAL "")
            list(APPEND configure -D${setting}=${${setting}})
        endif()
    endforeach()
    if(NOT GENERATOR MATCHES "^Visual Studio")
        list(APPEND configure -DCMAKE_BUILD_TYPE=${CONFIG})
        if(NOT "${CXX}" STREQUAL "")
            list(APPEND configure -DCMAKE_CXX_COMPILER=${CXX})
        endif()
    endif()
    set(${out} "${configure}" PARENT_SCOPE)
endfunction()
