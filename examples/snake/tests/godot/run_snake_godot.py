# SPDX-License-Identifier: Apache-2.0
"""Runs the Godot project of the snake example in a headless Godot.

Usage:
    python -I run_snake_godot.py schema <godot> <project_dir> <gdextension> <library> <schema_tool> <schema_json> <rules_hpp> <work_dir>

`schema` copies the project into <work_dir>, puts the extension next to it (the .gdextension file and the library
that the build made), and runs check_snake.gd: that the schema of the project is the one of the server and the
numbers the client copied from the rules are the rules' own, and that the plain functions of the game work.

It borrows the helpers of the runner of the extension (importing the project, running a program with a time
limit). The script only ever ends a process it started itself, and only when that process passed its limit.
"""
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "..", "extension", "tests"))
import run_godot_e2e as base  # noqa: E402

RUN_LIMIT = 90.0
# A run with fewer `OK` lines than this has skipped checks, whatever it printed at the end. Raise it when checks are added.
MIN_OK_CHECKS = 33
# What the output of Godot must not have: a script error stops a check without counting as a failure, so the output
# has to be clean as well.
BAD_OUTPUT = ("SCRIPT ERROR", "WARNING", "ERROR:")


def stage_project(project_dir, gdextension, library, work_dir):
    """Copies the project to work_dir without the .gdextension that points into the build folders and without the
    editor's cache, and puts the extension of the build in bin/."""
    if os.path.isdir(work_dir):
        shutil.rmtree(work_dir)
    project = os.path.join(work_dir, "project")
    shutil.copytree(project_dir, project, ignore=shutil.ignore_patterns(".godot", "tessera_net.gdextension"))
    shutil.copy(os.path.join(HERE, "check_snake.gd"), project)
    play_check = os.path.join(HERE, "play_check.gd")
    if os.path.isfile(play_check):
        shutil.copy(play_check, project)
    os.makedirs(os.path.join(project, "bin"))
    shutil.copy(library, os.path.join(project, "bin"))
    shutil.copy(gdextension, project)
    return project


def schema_hash(schema_tool, schema_json):
    """The hash of the schema file as the signed 64-bit number the GDScript has."""
    result = subprocess.run([schema_tool, "hash", schema_json], capture_output=True, text=True, check=True)
    value = int(result.stdout.strip(), 16)
    return value - 2**64 if value >= 2**63 else value


def numbers_of_the_rules(rules_hpp):
    """The four numbers the client has copied, read from the line of each in rules.hpp."""
    with open(rules_hpp, encoding="utf-8") as handle:
        text = handle.read()
    found = {}
    for key, name, kind in (
        ("speed", "speed", "float"),
        ("turn-rate", "turn_rate", "float"),
        ("points-per-segment", "points_per_segment", "uint32_t"),
        ("max-segments", "max_segments", "uint32_t"),
    ):
        match = re.search(rf"^\s*{kind} {name} = ([0-9.]+)f?;", text, re.MULTILINE)
        if not match:
            print(f"FAIL: could not find `{kind} {name} = ...;` in {rules_hpp}")
            return None
        found[key] = match.group(1)
    return found


def clean(output):
    return not any(mark in output for mark in BAD_OUTPUT)


def count_ok(output):
    return sum(1 for line in output.splitlines() if line.startswith("OK "))


def schema_mode(godot, project_dir, gdextension, library, schema_tool, schema_json, rules_hpp, work_dir):
    project = stage_project(project_dir, gdextension, library, work_dir)
    rules = numbers_of_the_rules(rules_hpp)
    if rules is None:
        return 1
    if not base.import_project(godot, project):
        return 1
    command = [
        godot, "--headless", "--path", project, "-s", "res://check_snake.gd", "--",
        f"--server-hash={schema_hash(schema_tool, schema_json)}",
    ] + [f"--{key}={value}" for key, value in rules.items()]
    code, output = base.run(command, RUN_LIMIT)
    print(output)
    if code is None:
        print("FAIL schema: passed the time limit")
        return 1
    if code != 0 or "SNAKE CHECK PASS" not in output:
        print(f"FAIL schema: exit code {code}")
        return 1
    if not clean(output):
        print("FAIL schema: Godot printed a script error, a warning or an error")
        return 1
    if count_ok(output) < MIN_OK_CHECKS:
        print(f"FAIL schema: fewer than {MIN_OK_CHECKS} checks reported OK")
        return 1
    print("SCHEMA RUN PASS")
    return 0


def main():
    if len(sys.argv) < 2 or sys.argv[1] != "schema" or len(sys.argv) != 10:
        print(__doc__)
        return 2
    godot, project_dir, gdextension, library, schema_tool, schema_json, rules_hpp, work_dir = (
        os.path.abspath(path) for path in sys.argv[2:10]
    )
    for path in (godot, gdextension, library, schema_tool, schema_json, rules_hpp):
        if not os.path.isfile(path):
            print(f"FAIL: the file does not exist: {path}")
            return 1
    if not os.path.isdir(project_dir):
        print(f"FAIL: the project folder does not exist: {project_dir}")
        return 1
    return schema_mode(godot, project_dir, gdextension, library, schema_tool, schema_json, rules_hpp, work_dir)


if __name__ == "__main__":
    sys.exit(main())
