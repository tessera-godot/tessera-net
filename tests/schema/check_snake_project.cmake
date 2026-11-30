# SPDX-License-Identifier: Apache-2.0
# Builds the snake example (examples/snake) as a project of its own, the way a game would: it brings this repository in
# as a folder, with add_subdirectory, and gets its C++ and its GDScript from tessera_schema_generate. The steps, each
# with its own message when it fails:
#   1. a copy of the example is configured (nothing may be downloaded) and built (the build writes the script, so the
#      copy is used, and the repository stays as it is);
#   2. the ctest of the project passes and holds the three tests of the example, and none of this repository's;
#   3. the script that the build wrote is the one kept in the example, byte for byte;
#   4. `generate --check` says that the files are what the schema makes.
# Run with:
#   cmake -DREPO=<this repository> -DEXAMPLE=<examples/snake> -DTOOL=<tessera_schema> -DWORK=<folder to use>
#         -DGENERATOR=<generator of this build> [-DPLATFORM=<platform>] [-DCXX=<compiler>] -DCONFIG=<Debug|Release>
#         [-DCMAKE_GENERATOR_TOOLSET=<toolset>] [-DCMAKE_GENERATOR_INSTANCE=<instance>] [-DCMAKE_MAKE_PROGRAM=<program>]
#         -P check_snake_project.cmake
foreach(variable REPO EXAMPLE TOOL WORK GENERATOR CONFIG)
    if(NOT DEFINED ${variable})
        message(FATAL_ERROR "check_snake_project.cmake needs -D${variable}=...")
    endif()
endforeach()

include("${CMAKE_CURRENT_LIST_DIR}/project_steps.cmake")

set(project "${WORK}/project")
set(build "${WORK}/build")
set(kept_script "${EXAMPLE}/godot/snake_schema.gd")
set(script "${project}/godot/snake_schema.gd")
set(regenerate "tessera_schema generate --gdscript ${kept_script} --gdscript-class SnakeSchema ${EXAMPLE}/schema.json")

file(REMOVE_RECURSE "${WORK}")
file(COPY "${EXAMPLE}/" DESTINATION "${project}")
# The build has to write the script itself, or there would be nothing to compare.
file(REMOVE "${script}")

project_configure_arguments(configure "${project}" "${build}")

run_step("configure the snake example as a project of its own" 0 "${CMAKE_COMMAND}" ${configure})
if(STEP_OUTPUT MATCHES "Downloading|git clone|FetchContent")
    message(FATAL_ERROR "Step \"configure the snake example\": the configure tried to download something, and it must not.\n${STEP_OUTPUT}")
endif()
run_step("build the snake example" 0 "${CMAKE_COMMAND}" --build "${build}" --config ${CONFIG} --parallel)
run_step("run the tests of the snake example" 0 "${CMAKE_CTEST_COMMAND}" --test-dir "${build}" -C ${CONFIG} --output-on-failure)
run_step("list the tests of the snake example" 0 "${CMAKE_CTEST_COMMAND}" --test-dir "${build}" -C ${CONFIG} -N)
if(NOT STEP_OUTPUT MATCHES "Total Tests: 3([^0-9]|$)")
    message(FATAL_ERROR "Step \"the project has only its own three tests\": the tests of this repository must be off when it "
                        "is a folder of another project, and ctest -N said:\n${STEP_OUTPUT}")
endif()

if(NOT EXISTS "${build}/generated/snake_schema.hpp")
    message(FATAL_ERROR "Step \"the header is made\": ${build}/generated/snake_schema.hpp was not written by the build.")
endif()
if(NOT EXISTS "${script}")
    message(FATAL_ERROR "Step \"the script is made\": the build did not write ${script}.")
endif()
if(NOT EXISTS "${kept_script}")
    message(FATAL_ERROR "Step \"the kept script\": ${kept_script} does not exist. Make it with this command:\n  ${regenerate}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${kept_script}" "${script}" RESULT_VARIABLE differ)
if(NOT differ EQUAL 0)
    message(FATAL_ERROR "Step \"the kept script is what the build makes\": ${kept_script} is not what the build wrote "
                        "from schema.json. Make it again with this command:\n  ${regenerate}")
endif()

run_step("check says the files are what the schema makes" 0
         "${TOOL}" generate --check --cpp "${build}/generated/snake_schema.hpp" --namespace snake::schema
         --gdscript "${script}" --gdscript-class SnakeSchema "${project}/schema.json")

message(STATUS "The snake example was built as a project of its own, and its files follow its schema")
