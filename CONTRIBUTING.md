# Contributing

Thank you for your interest. This project is in an early design phase, so the most helpful contributions
right now are feedback on the design, use cases, and measurements.

## Ground rules

- **Design first.** Larger changes start as an issue or a design note, and become an architecture decision
  record (see `docs/adr/`) when they affect the structure of the project.
- **Small, focused changes.** One concern per pull request.
- **Tests.** Every behavior change comes with automated tests. Network rules (determinism, reconciliation,
  relevancy) are always tested.
- **Measure, do not guess.** Performance numbers in the docs come from the benchmarks in `bench/`. If your
  change affects them, run the benchmark again and update `docs/benchmarks.md` and the charts
  (`python tools/make_charts.py`).
  To compare two builds on a machine that is busy, use `tools/bench_compare.ps1`: it alternates between them and
  prints the median and the difference.

## Code style

- C++20, formatted with `clang-format` 18.1.8 and the `.clang-format` in the repository (other versions format a
  few things differently). The check needs that exact version, which you can get without installing anything on
  your system, in a virtual environment:

  ```bash
  # Linux or macOS, once
  python3 -m venv ~/.tessera-format-venv
  ~/.tessera-format-venv/bin/python -m pip install --require-hashes -r tools/requirements-format.txt
  # then, whenever you want to check
  CLANG_FORMAT=~/.tessera-format-venv/bin/clang-format python3 tools/check_format.py
  ```

  ```powershell
  # Windows, once
  python -m venv $env:TEMP\tessera-format-venv
  & $env:TEMP\tessera-format-venv\Scripts\python.exe -m pip install --require-hashes -r tools\requirements-format.txt
  # then, whenever you want to check
  python tools\check_format.py --clang-format $env:TEMP\tessera-format-venv\Scripts\clang-format.exe
  ```

  The script lists the files that are not formatted; add `--fix` to format them. The CI runs the same check.
- Clean Code and SOLID: small units with one responsibility, dependencies through interfaces.
- Comments and identifiers in English. Comment the reason, not the obvious.
- No allocations on the per-tick hot path.
- The `core/` library must never depend on Godot.

## Documentation

Every user-facing feature needs documentation written for newcomers: what it is, how to use it, and a
working example. Keep the language simple and explain technical terms.

## Commit messages

Short, in the imperative mood, in English (for example: `Add entity handle type`).

## Building and testing

See the build section of the [README](README.md). All tests must pass before you open a pull request.

### The example projects as projects of their own

`-DTESSERA_TEST_SCHEMA_PROJECT=ON` (off by default) also tests the schema tool from outside: it builds `examples/game-schema`
and `examples/snake`, one after the other, as separate projects that have this repository as a folder, the way a game
would. Each one builds the core library and the tool a second time, and the snake example also runs its own tests. On
Windows that took about 44 s and 91 s in Debug (48 s and 61 s in Release) for the two tests, so the CI turns the option on
in a few of the jobs that build the server, and you can leave it off.

### Running the CI checks locally

The workflow in `.github/workflows/ci.yml` builds and tests with these presets, in Release and Debug, with and without
ENet (`server` is the server library and its tests, `enet` adds the ENet transport and the example server), and it
builds the default configuration, with every option off, on both systems:

```powershell
# Windows (Visual Studio 2022); CXXFLAGS makes a warning in our C++ an error, as in the workflow
$env:CXXFLAGS = "/WX"
cmake --preset windows-msvc-enet -DTESSERA_BUILD_BENCH=OFF
cmake --build --preset windows-msvc-enet-release
ctest --preset windows-msvc-enet-release
```

```bash
# Linux (CMake 3.21+, Ninja, GCC 11+ or Clang 14+ with libstdc++)
export CC=clang CXX=clang++ CXXFLAGS=-Werror
cmake --preset linux-enet-release
cmake --build --preset linux-enet-release
ctest --preset linux-enet-release
```

`CXXFLAGS` is read when CMake first configures a build directory, so set it before the first `cmake --preset`; in a
directory that already exists, delete it or use a new one. In the same way, `-DTESSERA_BUILD_BENCH=OFF` is kept in the
cache of `build/windows-msvc-enet`, and later configures keep it off until you pass `-DTESSERA_BUILD_BENCH=ON`. The
ENet presets need a Python 3 interpreter, which runs the test that sends signals to the example server.

Use `windows-msvc-server-*` or `linux-server-*` for the build without ENet. The CI runs Linux, so a change that touches
code the Linux build compiles is checked there; if you can, try it with both GCC and Clang.

### Building the Godot extension

The extension is off by default. Its presets turn on what it needs (ENet and the server) and the extension itself; the
first configure fetches godot-cpp at the commit named in `extension/CMakeLists.txt`.

```powershell
# Windows (Visual Studio 2022)
cmake --preset windows-msvc-extension-debug
cmake --build --preset windows-msvc-extension-debug
ctest --preset windows-msvc-extension-debug
```

```bash
# Linux (CMake 3.21+, Ninja, GCC 13 or Clang 18 with libstdc++: the versions the extension has been tried with)
cmake --preset linux-extension-debug
cmake --build --preset linux-extension-debug
ctest --preset linux-extension-debug
```

If you already have a copy of godot-cpp at that commit, add `-DFETCHCONTENT_SOURCE_DIR_GODOT_CPP=<path>` to the first
command and nothing is fetched. Each build is for one godot-cpp target (`template_debug` or `template_release`), so there
is one preset for each. The tests that need no Godot run with `ctest`. The test that runs a headless Godot against the
example server is registered only when you pass `-DTESSERA_EXTENSION_GODOT=<path to a Godot executable>` to the first
command. The CI workflow runs it in the Linux Debug jobs, with the official Godot 4.7.2 (pinned by version and SHA-512
sum in `.github/workflows/ci.yml`). A warning that the extension prints on purpose (a prediction rule that fails turns
the prediction off with one) is counted by that test: the run fails if the warnings are not the expected ones.

The same option registers `tessera_snake_godot`, which runs the Godot project of the snake example in a headless Godot. The example
has a second test of its own, `snake_godot_play`, that plays the client against the real server; it is registered by the
example when you configure it with `-DSNAKE_WITH_ENET=ON -DSNAKE_GODOT=<Godot executable> -DSNAKE_EXTENSION_BUILD=<the extension folder of
a build of this repository>`, and the CI does not run it.

### Running with sanitizers

On Linux, with GCC or Clang and their sanitizer runtime installed, this builds the core, the server, ENet and the
extension with AddressSanitizer and UBSan and runs the tests that need no Godot; a memory error or undefined behavior
stops the test with a report:

```bash
cmake --preset linux-extension-sanitize
cmake --build --preset linux-extension-sanitize
ctest --preset linux-extension-sanitize
```

The library is not loaded into Godot in this build, because Godot itself is not built with the sanitizers. The option
behind the preset is `-DTESSERA_SANITIZE=address,undefined`; it is empty by default and does not work with MSVC. The CI
workflow runs this preset with GCC and with Clang.
