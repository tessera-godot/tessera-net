# Changelog

All notable changes to this project are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [Unreleased]

### Changed
- The snake client no longer measures the lateness of the states itself: the delay of the bodies and of the other heads is the one the
  framework picks, from 2 to 8 ticks (before, the bodies had 4 ticks fixed and the heads their own, from 2 to 8). The line of `--stats` and
  `F3` has `lateness` in the group of the heads. Only the client changed: the server and the schema are the same.
- The interpolator keeps `max(delay_ticks, max_delay_ticks) + 6` states of each entity, which is what it kept before when `max_delay_ticks` is 0.
- The angle of a predicted entity now fades to the corrected value the short way round, in `smoothing_seconds`, like a position,
  instead of changing at once. There is no switch for the angle alone: `smoothing_seconds` set to 0 also stops the position from
  sliding, and with `smoothing_max_seconds` above 0 the angle still slides. An integer and an enum still change at once, and an
  error of the angle alone never makes the shown value jump.
- The snake client corrects the prediction of your head in 0.15 s for a small error and up to 0.4 s for one as big as the snap
  distance, and its heading fades the same way. Only the client changed: the server and the schema are the same. The line of
  `--stats` and `F3` shows `angle_error` in the group of the prediction.
- The schema of the snake example changed (its hash is new), so a client and a server have to be built from the same commit.
- The README of the snake example now says that a game against the container on Coolify was played from outside, with two players on
  different networks. It was not measured in a way that can be repeated, and the server has no authentication and no encryption.
- The snake client shows the bodies of the other snakes 4 ticks (about 133 ms) in the past instead of 2, so that a pause or jitter of
  the network of up to about 100 ms does not leave the smoothing without a state. Their heads have a delay of their own (see below).
  Only the client changed: the server and the schema are the same.

### Added
- `max_delay_ticks`, a delay of the interpolation that follows how late the states arrive. It is `InterpolationConfig::max_delay_ticks`
  in the core (0, the default, keeps the delay fixed as before) and the third argument of `set_interpolation` in Godot: `delay_ticks`
  becomes the shortest delay and the longest is `max_delay_ticks`. The delay goes up at once, waits 2 seconds and comes down a tick a
  second. The core also has `Interpolator::SetTickRate` (`ClientReplica` calls it with the tick rate of the server) and `SlidingExtreme`.
- `InterpolationStats::delay_target_ticks`, `lateness_ms` and `delay_changes`, and the keys `max_delay_ticks`, `delay_target_ticks`,
  `lateness_ms` and `delay_changes` of `get_interpolation_stats()`.
- `smoothing_max_seconds`: the longest a correction of the prediction may take (0 to 5 seconds). It is `PredictionConfig::smoothing_max_seconds`
  in the core, a third number of `Predictor::SetSettings` and `ClientReplica::SetPredictionSettings` (the calls with two numbers stay,
  and keep the value), and the property `smoothing_max_seconds` of `TesseraClient`. A correction takes from `smoothing_seconds`, for a
  position that is right, up to this, for a position that is `snap_distance` off, in proportion. The default, 0, means the same as
  `smoothing_seconds`, which is how it was.
- `PredictionStats::last_angle_error` (radians, the shorter way round) and the key `last_angle_error` of `get_prediction_stats()`.
- The snake client draws the body of your own snake along the path of its head, corrects the prediction of your head more softly,
  keeps the other heads going for up to 300 ms when no state arrives, and chooses their delay from how late the states come. The line of
  `--stats` and `F3` has a new group, `heads`. Only the client changed: the server and the schema are the same.
- `ClientReplica::ConfirmedInputSequence()` gives the newest input the server says it used, from the number that every state
  buffer already carried (no change to the protocol). `InputRoundTrip`, in the core, measures how long the inputs take to come
  back confirmed: the average, the worst and the last of the newest 120, and `silent_ms`, how long the server has been quiet
  about inputs that wait. It takes the time from the caller, in milliseconds.
- `TesseraClient` has two new calls: `get_confirmed_input_sequence()` and `get_input_round_trip()` (a dictionary with `samples`,
  `mean_ms`, `worst_ms`, `last_ms` and `silent_ms`), measured with the clock of Godot. The guide has a section about them.
- The server writes a `pace` line right after each `summary` line, with the ticks a second that really ran, the longest time
  between two ticks and how many ticks came late, in the same window and with the same `summary_interval`.
- The snake client shows the average and the worst of the last 120 round trips of its inputs, the counters of the smoothing and
  of the prediction, in the line of `--stats` and on `F3`. The ping comes from `get_input_round_trip()`, and `lost` counts the
  inputs sent while the server had been silent about the inputs for 2 seconds or more.
- `tessera_schema generate --check`, with the same arguments as `generate`: it says, for each output, whether the file is
  what the tool makes from the schema now (`up to date`), or is different or missing, and writes nothing (not a file, not
  a folder, not a temporary file). A file that is not up to date is reported with the command that makes it again, and
  with a note when only the line endings differ. The exit code is 0 when every file is up to date, 1 when one is
  different or missing, 2 for a wrong command line and 3 for a file that cannot be read.
- Two CMake functions, in `schema/cmake/tessera_schema.cmake`, for a project that brings this repository in with
  `add_subdirectory` and `TESSERA_BUILD_SCHEMA_TOOL=ON`: `tessera_schema_generate` makes the C++ header and the GDScript
  of a schema file while the project is built, and `tessera_schema_check_test` registers a `ctest` test that runs
  `generate --check` on files you keep in the repository. A call that is put together wrong stops the configure with a message that
  says how to write it; a value that the tool refuses (a `NAMESPACE` such as `std`) stops the build instead. See `docs/reference/schema-file.md`.
- An example project, `examples/game-schema`: a schema file with two types, a small server program that uses the
  generated header, and the generated script, kept in the repository.
- A guide, `docs/guides/describe-your-entities-once.md`, that goes through the example from the schema file to the
  server and the client. A test (`tests/schema/test_guide.cpp`) checks that every block of code in it is an excerpt of
  the file it names, that every block of output is what the tool prints, that the text quotes no long numbers of its
  own, and that its links point to files that exist.
- The option `TESSERA_TEST_SCHEMA_PROJECT` (off by default) adds the test `tessera_schema_in_a_project`: it copies the
  example, builds it as a project of its own that has this repository as a folder, checks that the script the build writes
  is the one kept in the example, and that `--check` follows a change in the schema file. It takes about a minute
  (about 44 s in Debug and 48 s in Release on a Windows machine), and the CI turns it on in a few of the jobs
  that build the server (see `CONTRIBUTING.md`).
- An example game, `examples/snake`: a multiplayer snake server written from that guide, as a project of its own. It has a
  schema file with three types (`head`, `segment` and `food`; a body is one entity for each segment), the rules as a
  library with no network and no clock, the game for `ServerHost` (`snake::Game`), tests of the rules and of the server
  with simulated players, and a program that plays it with bots and prints how long a tick takes and how much is sent.
  With `-DSNAKE_WITH_ENET=ON` it also builds a server and a terminal client over ENet.
- A second test under `TESSERA_TEST_SCHEMA_PROJECT`, `tessera_snake_in_a_project`: it builds `examples/snake` as a project of
  its own, runs its three tests, and checks that the script the build writes is the one kept in the example. Nothing else
  changed: the counts of the test programs are the same, no message, no protocol version (still 3), no hash, and nothing
  in the core library, the server library or the extension.
- A Godot client for the snake game, in `examples/snake/godot`, a project that loads, without a window, once the extension is
  built with the presets of this repository (it has not been opened in the editor with a window): the arena seen from above, your own snake predicted (position and heading) and the
  rest smoothed, your score and length, a leaderboard of the ten highest scores, a minimap of the whole world, and a screen
  where you type a name that the other players see and that is remembered. The code to reconnect on its own, copied from the demo, is there, and it has not been tried from end to end. See
  `examples/snake/README.md` for how to run a server and two clients.
- The snake body follows the path of the head, one segment each meter of that path. Before, each segment followed the one in
  front and stayed put when it was close, so a snake that kept turning in a tight circle piled its tail into a heap that never
  moved again. In the Godot client, W, A, S, D and the arrow keys are directions on the screen (two together make a diagonal),
  and the mouse steers when no key is down; the client turns the snake the short way towards the direction, with a small dead
  zone, and sends the same one byte of input as before.
- A fourth type in the snake schema, `blip`: one for each snake, always relevant (every player is sent every blip, wherever
  it is), with a position rounded to 4 m, the owner, the score and the name. The minimap and the leaderboard come from it. The
  name is sent in the bytes of the input of the player, after the turn, and travels as an integer of 60 bits (ten
  characters of six bits). The schema hash of the example changed; the hashes of the first three types did not.
- A limit on the food in the snake world, `Rules::food_cap` (8000 by default): the oldest pieces go when there are more,
  and `snake_measure` takes `--food-cap=` and says how many points decayed.
- Two tests of the Godot client without a window. `tessera_snake_godot` is registered with the test of the extension when
  you pass `-DTESSERA_EXTENSION_GODOT=<Godot executable>`: the hash of the script of the schema is the server's, the numbers the
  client copied from the rules are the rules', and the plain functions and the screens work. It adds one test to the `ctest` of
  the extension with Godot (14, 16 with `TESSERA_TEST_SCHEMA_PROJECT=ON`); the Release and sanitizer builds are as they were.
  `snake_godot_play`, registered by the example with `-DSNAKE_WITH_ENET=ON -DSNAKE_GODOT=<Godot executable>
  -DSNAKE_EXTENSION_BUILD=<the extension folder of a build>`, plays the client against the real `snake_server` for a few
  seconds. The CI checks that the first one is registered in the Linux debug jobs of the extension.
- `docs/known-gaps.md`: what we found missing or awkward while writing the game, and a short table of what it costs. The guide
  "Describe your entities once" has a new section on a game with several kinds of entity, and its notes on the server, ENet
  and the sanitizers were corrected.
- The snakes of the snake example grow. The head and the body get wider as the score goes up, from 0.5 m to 2 m (the
  radius follows the square root of the score, up to `Rules::radius_full_score`, 1024 points), and the radius of each snake is
  what counts for a head that runs into a body, for two heads that meet, for a head that reaches a piece of food, for the wall
  of the world (the edge of the head, not its middle) and for how far from the others a new snake appears. The spacing between
  segments is still 1 m, so the body, the trail and what is sent for the segments are as they were. The Godot client works the
  radius out from the score (its own from its head, the others from their blips) and draws it.
- The food that a dead snake leaves stands out for `Rules::dropped_food_ticks` (600, twenty seconds): the schema has a new
  property on `food`, `dropped_by` (0 for ordinary food, otherwise the number of the snake plus one), the server writes it and
  clears it when the time is up (the same entity, the same points, in the same place), and the client draws the piece bigger, with a
  stronger light and in the color of that snake.
- `Game::ObserversFor` and `Rules::max_view_scale`: a snake that has grown can see a bigger window through up to four
  observers around its head, and the client can widen the camera to match (`SnakeLogic.zoom_for` and `ease_view_scale`). It is
  off (`max_view_scale` is 1), because it made the server's tick longer than its time in the cases that were measured;
  `docs/known-gaps.md` has the numbers and the command.
- `snake_measure` takes `--max-radius-scale=`, `--max-view-scale=` and `--dropped-ticks=`, and says what it used on its
  first line. The example has 129 tests of the rules (it had 103) and 33 of the server (it had 26), and the check of the client
  in a Godot without a window has 63 checks (it had 46).
- Nothing changed in `core/`, `server/`, `extension/`, the protocol (still version 3) or the hashes of the existing types;
  the counts of the other test programs are the same, and the end-to-end test of the extension still has 49 checks.
- Tests: `tessera_schema_tests` has 154 tests (it had 134), and the `ctest` of the presets that build the server has one
  more test, `tessera_schema_function_usage` (7 for the server preset, 10 for the ENet one, 13 for the extension in
  Debug and 12 in Release), and one more with `TESSERA_TEST_SCHEMA_PROJECT=ON`.
- `tessera_schema generate --gdscript <output.gd> [--gdscript-class Name]` writes the GDScript of the client from the same
  schema file as the C++: a script with a `class_name` (`GameSchema` unless you choose another), a constant
  `TYPE_<NAME>` for each type, `const HASH: int` (the hash of the file as a signed 64-bit integer, so it can be
  negative) and `static func create() -> TesseraSchema`, which makes the schema with `add_type` and reports a type
  that is refused with `push_error`. One call can write both the header and the script. The class name has to be
  PascalCase and cannot be a name that Godot uses (a list of 1,075 names from Godot 4.7.2 and this extension is built
  into the tool). Numbers are written as the text with the fewest digits that gives the same `float`; the output is the same bytes on
  every run, and on Windows and Linux. `add_type` by hand still works. See `docs/reference/schema-file.md`.
- The Godot demo describes its entities with a generated script, `examples/godot-client-demo/example_schema.gd`, made
  from `server/example/example_schema.json` and kept in the repository. A new test in the `ctest` of every preset that
  builds the server, `tessera_schema_demo_check`, makes it again and fails if the kept one is out of date.
- The headless Godot test checks the generated scripts against the extension: for the demo schema and for a test file
  with one property of every kind (generated in the build, with a negative `HASH`), `create().get_hash()` is the `HASH`
  of the script; two calls of `create()` give two schemas; and the `TYPE_` constants are the type numbers the example
  server puts in its entity ids. It has 49 checks (it had 46).
- Tests: `tessera_schema_tests` has 134 tests (it had 104) and the `ctest` of the presets that build the server has one
  more test; the other test programs are unchanged (661, 16, 99, 5 on Windows and 8 on Linux, 79). No message, no
  protocol version (still 3), no hash and nothing in the extension library or the server changed.
- A schema file and a tool that makes the server's C++ from it. The entities can be described once, in a JSON file
  (`format_version`, types, properties; the keys and kinds are the ones `TesseraSchema.add_type` takes), and
  `tessera_schema` has three commands: `check` (reads the file, checks it with `ReplicationSchema` itself and prints the
  hash it computes), `hash`, and `generate --cpp <output> [--namespace a::b]`, which writes a header with the column
  structs, the constants, `AddGeneratedTypes`, a function that makes the table of each type with the shard and the type in
  its ids, and the hash of the file as `kSchemaHash`. Errors say the file, the line and the column, and, where there is an obvious one, how to fix them.
  The JSON reader is part of the tool (no new dependency) and reads at most 1 MiB, 16 levels deep. The generated header is
  the same bytes on every run (a test generates it twice and compares it with a copy kept in the repository), and a schema
  that does not check never writes a file. See `docs/reference/schema-file.md` and
  [0020](docs/adr/0020-one-schema-file-and-generated-cpp.md) (Proposed).
- The option `TESSERA_BUILD_SCHEMA_TOOL` (off by default) builds the tool; `TESSERA_BUILD_SERVER=ON` builds it too. The
  default build is unchanged: it still has 661 tests.
- The example server now takes its entities from `server/example/example_schema.json`: the build makes the header in the
  build folder and nothing generated is kept in the source tree, and `example_game.hpp` has no `AddType` of its own. The
  hash of its schema is the same as before (`339718250426401488` with players, `1615724867110258213` for the entity type
  alone), tests pin both numbers and compare the schema with a copy of the one that was written by hand, and no message
  and no behavior changed: the protocol stays at version 3, and the extension and the demo are as they were.
- Tests: `tessera_schema_tests` (104 tests, new) are built and run by every preset that builds the server, and the ctest of
  those presets has two more tests that run the real tool (`tessera_schema_cli_stable`, `tessera_schema_example_check`). `tessera_server_tests`
  has 99 tests (it had 93).
- A format check. `tools/check_format.py` checks, or with `--fix` rewrites, every C++ file that git tracks with
  `clang-format` 18.1.8, the version pinned (with the hashes of its files) in `tools/requirements-format.txt`; it
  refuses any other version. The CI has a `Format` job that runs the same check. `CONTRIBUTING.md` says how to get that
  `clang-format` in a virtual environment, so that nothing is installed on your system.
- Sanitizer builds. The option `TESSERA_SANITIZE` (empty by default, for GCC and Clang) builds everything with the
  sanitizers it names, and the preset `linux-extension-sanitize` uses `address,undefined` and runs the tests that need no
  Godot; the library is not loaded into Godot there. The CI has a `Sanitizers` job with GCC and Clang. ENet's own code is
  built without the two checks that flag how it marks the 32nd fragment of a word (`1 << 31` on a signed integer) and how
  it takes the offset of a header field (through a null pointer); our code and every other check stay on.
- The headless Godot test runs in the CI, in the Linux debug jobs, with the official Godot 4.7.2 downloaded and checked
  against a pinned SHA-512 sum; a step makes the job fail if the test is not registered.
- The headless Godot test counts the warnings of the client: the three prediction rules that fail on purpose must give
  exactly the three expected warnings, and any other `TesseraClient:` warning fails the run.
- `tools/bench_compare.ps1`, which compares the network benchmark of two builds on a machine that is busy, is now
  described in `bench/README.md` and `CONTRIBUTING.md`.
- In the demo project, when the connection drops the demo tries again on its own: after 0.5, 1, 2 and 4 seconds and every
  5 seconds from then on, each wait shifted by up to 20 percent so that clients that lost a server together do not come
  back together. It comes back as a new player, with a new sphere and the prediction set again. A refusal from the server
  is not tried again, and neither is a connection the demo closed itself. The label counts down, for example
  `reconnecting in 3 s (attempt 2)`. The extension and the server did not change, and no message did: the protocol stays
  at version 3.
- Tests for what a client that comes back depends on. The server tests over real sockets (5 on Windows and 8 on Linux, they had 2 and 5) cover
  a client that leaves with notice, one that goes silent (released by ENet after about 6 seconds in loopback on the
  machine where it was measured) and a new client that arrives in between and gets an entity of its own. The extension
  tests (79, they had 77) and the headless Godot test cover a client that drops and connects again several times, with
  the interpolation kept and no prediction until it is set again, and a server that is restarted on the same port under
  a client. The headless Godot test also calls the reconnect timing of the demo. The default build still has 661 tests.
- In the guide to the client in Godot, a section "Reconnecting" with the pattern the demo uses and what a client that
  comes back is. Coming back as the same player does not exist yet.
- Interpolation of the other entities. The core has `Interpolator` and, in `ClientReplica`, `SetInterpolation`,
  `ClearInterpolation`, `AdvanceInterpolation`, `InterpolationSet`, `Interpolating`, `InterpolationSettings`,
  `InterpolationInfo`, `DisplayedTick`, `InterpolationLag`, `InterpolationMemoryBytes`, `InterpolationEntities`,
  `InterpolationStateCount`, `InterpolationStateTick`, `DisplayedWords`, `DisplayedValue` and `StateTickOf`. Each visible
  entity keeps its newest states and the client shows it a few ticks in the past (2 by default, about 66 milliseconds
  at 30 ticks a second): a position is blended between the two states on either side of that moment, an angle goes the
  short way round, and an integer, an enum or a set of flags changes all at once. Nothing is extrapolated: a state that is
  late makes the entity wait. Two neighbouring states more than 8 ticks or more than 2.5 world units apart are not
  blended, so a teleport or a long silence is not slid through. `ReceiverState::Apply` takes an optional
  `IRecordObserver`. It is off unless set, and costs nothing while it is off. No message changed: the protocol stays at
  version 3.
- In the Godot extension, `TesseraClient.set_interpolation(delay_ticks = 2, snap_distance = 2.5)`,
  `clear_interpolation()`, `get_interpolated_property(id, name)`, `is_interpolating()` and `get_interpolation_stats()`.
  `poll()` moves the time shown. For the predicted entity `get_interpolated_property` gives what
  `get_predicted_property` gives. None of these calls is refused inside a prediction rule.
- In the demo project, the other spheres are interpolated, and the label shows the delay.
- A benchmark of what interpolation costs with 1,000 and 10,000 visible entities (`tessera_net_bench_interpolation`; see
  [benchmarks](docs/benchmarks.md#9-interpolation-on-the-client)).
- Tests: the default build now has 659 tests (it had 592), with a counter of memory allocations that shows that taking in
  states and reading values allocate nothing; the server tests (93, they had 83) check interpolation against the example
  server on a simulated network that loses, duplicates and delays messages, and measure the gaps under a budget of
  bytes; the extension tests and the headless Godot test cover the new calls.
- Architecture decision record 0019, "Interpolation of the other entities" (Proposed).
- Prediction and reconciliation of the player's own entity. The core has `Predictor` and, in `ClientReplica`,
  `SetPrediction`, `SetPredictionSettings`, `ClearPrediction`, `AdvancePrediction`, `Prediction`, `PredictionInfo`,
  `PredictionPending`, `PredictedComponents`, `Predicted` and `TickRate`: the game gives a movement rule, `SendInput`
  applies it at once, and each state buffer drops the inputs the server has used, starts from the server's state and
  applies the rest. The difference slides away in 100 milliseconds, or the shown state jumps above 2 world units (both
  can be changed). `ServerStats::input_confirmations_sent` counts the buffers that only confirm an input.
- In the Godot extension, `TesseraClient.set_prediction(entity, properties, rule)`, `clear_prediction()`,
  `get_predicted_property(id, name)`, `is_predicting()`, `get_prediction_stats()` and the properties
  `smoothing_seconds` and `snap_distance`. A rule that fails turns the prediction off with one warning. A rule must not
  call back into the client: while it runs, `send_input`, `poll`, `connect_to`, `disconnect_from_server`,
  `set_prediction` and `clear_prediction` are refused, with the reason in `get_last_error()`.
- In the demo project, the green sphere is predicted with the movement rule of the example server written in GDScript,
  and the label shows the size of the last correction.
- Tests: the default build now has 592 tests (it had 539), with a test of the prediction against the example server on a
  simulated network that loses, duplicates and delays messages; the server tests, the extension tests and the headless
  Godot test cover the prediction too.
- Architecture decision record 0018, "Prediction and reconciliation" (Proposed).
- Player input, from the client to the server. A new message, `Input`, carries up to 4 inputs (the newest and the 3
  before it), each with a sequence number and up to 16 bytes that the game defines. The server hands each new input to
  the game once and in order (`IGameLogic::OnPlayerInput`, `ReplicationServer::SetInputHandler`), drops repeats and
  late ones, and limits how many a player can have handled per tick (`ServerConfig::max_inputs_per_tick`, 8 by
  default). `ServerStats` counts the inputs delivered, repeated, old and dropped; `ClientStats` counts the inputs sent and
  refused. The client sends with `ClientReplica::SendInput`, which gives the sequence number, or 0 when nothing was sent.
- In the Godot extension, `TesseraClient.send_input(bytes)` and `TesseraClient.get_connection_id()`.
- The example server started with `--players` makes one entity for each connected player (type 2, with a position and
  the owner's connection id), moves it with the two input bytes it receives, keeps the player's observer with it and
  removes it when the player leaves. Without `--players` nothing changes, the schema hash included.
- In the demo project, the player's own sphere (green; the other players' are orange) moves with W, A, S and D. There is
  no prediction yet: the sphere moves one round trip after the key press.
- Tests: the default build now has 539 tests (it had 495), with a test of the input against a simulated network that loses
  30 percent of what the client sends; the server tests, the extension tests and the headless Godot test cover the
  example's players and the two new calls.
- Architecture decision record 0017, "Player input" (Accepted).
- A Dockerfile and a Compose file for the snake server, in `examples/snake/deploy`, and a section of the example's README
  that says how to run it with Docker or Coolify (the server has no authentication and no encryption, and the README says
  so). The image is built from the source and runs as a user without privileges; it was built and run in Docker on Windows,
  and it has not been run on Coolify yet. The port on the host is `SNAKE_HOST_PORT` (7777 if it is not set), for a host where
  7777 is taken, and the steps for Coolify use `/examples/snake/deploy` as the base directory, which is where Coolify resolves
  the paths of the Compose file from. The image was built on Coolify; a game against it from outside has not been checked.
- `snake_server` now stops on SIGTERM and SIGINT (Linux) and on Ctrl+C and Ctrl+Break (Windows), after the tick in progress
  and with code 0. Before, it was ended by the system, and as the main process of a container it ignored the SIGTERM of
  `docker stop` until Docker killed it. The test `snake_server_stops_on_signal` runs the server and sends it the signal
  (with `-DSNAKE_WITH_ENET=ON`).

### Changed
- The schema of the snake example has a new property on `food`, so its hash is another one (`godot/snake_schema.gd` and the number
  that a test pins were changed together). A head now dies when the edge
  of the head crosses the wall of the world, half a meter before its middle does for a new snake.
- The table of what the snake example costs, in `docs/known-gaps.md`, was measured again, and has the cost of a bigger view. The numbers
  are not the ones it had: the program, the rules and the way the body is laid out have changed since they were written. Most of the
  difference is the body that follows the path of the head, which makes every segment move and be sent (65.1 to 91.2 kbps for 128
  players of 60 points, and 147.8 to 217.9 for 150 points); the growth of the snakes is between -4 and +3 percent of that.
- `Rules::Validate` refuses a `max_view_scale` above 2: the four observers of `Game::ObserversFor` cover a window up to twice the
  size of the camera's.
- The schema of the snake example has a fourth type, so its hash is another one (`godot/snake_schema.gd` and the number
  that a test pins were changed together). The notes of the guide "Describe your entities once" about the server library, ENet
  and the sanitizers were corrected, and the guide "Using the client in Godot" points to the snake client for a movement that turns.
- `tessera_schema_generate_cpp`, the function that was used inside this repository only, is gone: `tessera_schema_generate`
  replaces it (`OUTPUT` is `CPP` now) and every use here was changed. The test of the demo script,
  `tessera_schema_demo_check`, has the same name and now comes from `tessera_schema_check_test`; the test project of the
  extension has its `all_kinds_schema.gd` written by `tessera_schema_generate`.
- When this repository is added to another project as a folder, its own tests are not built there unless
  `TESSERA_BUILD_TESTS` is switched on (`TESSERA_BUILD_TESTS` is still `ON` when it is the top-level project).
- Not changed: no message, no protocol version (still 3), no hash, and nothing in the extension library or the server
  library. The generated files are the same bytes as before.
- The Godot demo takes its description of the entities from the generated script `example_schema.gd` instead of two
  `add_type` calls in `main.gd`. `add_type` by hand is unchanged.
- Numbers in the generated C++ (`step` and `range`) are written by the same function as the ones in the GDScript, which
  gives the text with the fewest digits for the same `float` the same way in every standard library; for the values that are used
  (such as `0.01` and `2048.0`) the text did not change, and the sample header kept in the tests is the same.
- The C++ code was formatted with `clang-format` (the `.clang-format` did not change), in one commit for each of
  `core/include`, `core/src`, `server`, `extension`, `tests` and `bench`: 79 of the 174 files. Nothing else changed in
  those commits: the test counts are the same as before (661, 16, 93, 8 on Linux and 5 on Windows, 79; no message
  format changed), and the compiled objects of the core, the server and the extension are byte for byte the same on
  Linux with GCC. The tests, and one benchmark file, differ only where a line number is printed or the order of the
  `#include` lines moved.
- The roadmap says that records 0018 and 0019 are accepted, and `tools/build.sh` names the right number of tests.
- **The protocol version is now 3** (0.2.0-alpha spoke version 1). Clients and servers of 0.2.0-alpha no longer connect to
  the new ones: the server refuses their hello with `VersionMismatch`. Version 2 added the `Input` message; version 3
  adds a field to the header of the `StateBuffer`, the newest input of the player that the state reflects. No other
  message changed.
- The server sends a buffer with only the header to a player that is sending input while nothing about its entities
  changes, so that the input is confirmed. While the bandwidth budget leaves entities out of a player's buffer, the
  buffer keeps the input number it sent before, because its state is behind the inputs the server has read.

## [0.2.0-alpha] - 2026-11-13

### Added
- A first Godot client: the GDExtension `tessera_net` (in `extension/`) with `TesseraSchema`, which describes the types of
  entity and their properties in GDScript, and `TesseraClient`, which connects to a server over ENet, is read with
  `poll()`, and tells a script about entities with signals. It is built only with `-DTESSERA_BUILD_EXTENSION=ON` (off by
  default; with it off nothing is fetched and the 495 tests are unchanged), which fetches godot-cpp at one pinned commit
  and needs the ENet and server options. ENet is linked into the library with its symbols hidden, and a test fails if the
  library exports anything but its entry point. The code that does not need Godot is its own library with its own tests
  (`tessera_extension_tests`). It has been loaded into Godot 4.7.2 on Windows and tested end to end in a headless Godot
  against the example server; on Linux the same test was run locally, in a container, with a Godot built from source.
  The CI workflow does not run it, because there is no Linux Godot binary we could pin and verify.
- Presets `windows-msvc-extension-debug`, `windows-msvc-extension-release`, `linux-extension-debug` and
  `linux-extension-release`, and two jobs in the CI workflow that build the extension and run its tests on Ubuntu (GCC
  and Clang) and Windows (MSVC). They pass in GitHub Actions.
- A demo project, `examples/godot-client-demo`, the guide "Using the client in Godot" and architecture decision record
  0016.
- The dedicated server as a library, `tessera_server` (in `server/`), built only with `-DTESSERA_BUILD_SERVER=ON`
  (off by default; with it off the build and the 495 tests are unchanged). Settings from a file and from arguments
  with clear errors, a fixed-rate tick loop (`ServerHost`) around a game that implements `IGameLogic`, a clean stop that
  is safe from a signal handler, a log with time stamps and levels, an optional summary line (tick, players, bytes
  per second) and a `shard_id` that reaches the entity ids.
- `tessera_example_server`, a small game on a real UDP port over ENet, as the model for your own server, and tests for it:
  the library on a simulated network, the example over ENet in loopback, and a script that starts it as a process and
  sends it signals.
- The `windows-msvc-server` preset, Linux presets (`linux-debug`, `linux-server-*` and `linux-enet-*`), and a CI
  workflow that builds and tests Ubuntu (GCC and Clang) and Windows (MSVC), in Release and Debug, with and without ENet,
  with warnings as errors.
- A section "Running a server" in the networking reference, `server/README.md` and architecture decision record 0014.
- A section about running the checks of the CI locally in `CONTRIBUTING.md`.

### Changed
- Portability fixes found while preparing the Linux build: a function that only an assertion uses is marked as such, and
  the events of the ENet transport are built with all their members. No behavior changes.

## [0.1.0-alpha] - 2026-11-11

### Added
- An optional transport over real sockets: `EnetServerTransport` and `EnetClientTransport`, implementations of
  `ITransport` on ENet 1.3.18 (MIT), built only with `-DTESSERA_BUILD_ENET=ON` (off by default; the option
  downloads ENet, and with it off the build and the 495 tests are unchanged). Sixteen tests in their own executable,
  `tessera_net_enet_tests`, and the `windows-msvc-enet` preset. A section "Over real sockets (ENet)" in the networking
  reference, with an example that is compiled and run as a test, and architecture decision record 0013.
- `bench/head-to-head`: `tessera_h2h_server` and `tessera_h2h_bot` (the Godot baseline scenario on a Tessera Net server
  over ENet) and `run.py`, which runs them, checks that every bot ends with the server's state, and can alternate
  them with the Godot baseline. `tessera_net_bench indicator` prints the time of one `WriteRecord`, the check of how busy
  the machine is.
- Section 8 of the benchmarks page, Tessera Net and Godot's built-in replication in the same scenario (500 to 10,000
  entities, 8 clients, 20 Hz, localhost, median of three alternated rounds): our server kept its 20 Hz tick at every
  size with 4.9 to 7.0 times less CPU and 2.6 to 5.0 times fewer bytes sent to each client, with the caveats on the page
  (the Godot server was saturated at 10,000 entities, the two programs do different work, and the machine had
  background load); and a separate table with the spatial relevancy on.
- `tessera_net_bench network-curve`: the network benchmark at five amounts of change per tick (about 1, 1,000, 2,985,
  10,000 and 33,333 entities moving), with 1 thread and 8 workers, a fitted line as information, and a check that the
  bytes sent are the same with 1 and 8 workers at every point. A chart for it, a subsection of section 7 on the
  benchmarks page, and architecture decision record 0012. The time of the phase grows with the entities
  that move: 1.19 ms on one thread with about one moving, 3.51 ms with 1,000 and 38.08 ms with 33,333, and the curve
  is not a straight line.
- `TESSERA_PROFILE` build option (and the `windows-msvc-profile` preset): the network benchmark prints how long each
  stage of the server's tick takes. The timers do not exist in any other build.
- Pacing and a bandwidth budget for each player: an entity that was sent is sent again only after the player's
  measured round trip (plus a margin), a bucket of bytes with a rate, a peak over 10 seconds and a cap on the size
  of a buffer, and a priority (how long an entity has waited times the weight of its type) for when there is not
  room for everything. In the network benchmark a player gets about 98 kbps on average and 173 kbps at the busiest
  10 seconds (goals: 100 and 200), and 1.09 records per change instead of 3.3. The price is that each entity reaches
  a player less often than it changes when the world changes more than the budget carries. New fields in
  `ReplicationConfig` and `ServerConfig`; the server's defaults are a budget of 100 kbps. See
  `docs/reference/replicated-state.md` and `docs/adr/0011-priority-and-bandwidth-budget.md`.
- Networking: `ITransport` (whole messages on a reliable ordered and an unreliable channel), `SimulatedNetwork`
  (an in-memory network with loss, duplicates, delay and a seed), the protocol (hello from each side, event
  batches, state buffers and acks), `ReplicationServer` (the whole network phase of a tick) and `ClientReplica`
  (applies events in order and state whole or not at all, and confirms it). End-to-end tests with real
  relevancy over a bad network, with 128 players and with random input. See `docs/reference/networking.md`.
- Network benchmark (128 players, 200,000 entities, 5% loss), a chart for it, and a section 7 on the
  benchmarks page. It converges; with the budget above the bytes are within the goal, and the time of the phase
  (about 32 ms per tick on one thread against 3.3 ms) is not yet. Run `tessera_net_bench network` to run it
  alone.
- Architecture decision record 0010 (transport and protocol).
- `ClientReplica::Disconnect()`.
- Replicated state (`ReplicationEngine`, `ReceiverState`): property descriptors for positions, angles, integers,
  bit masks and enums, quantization, and a buffer for each player that holds only what differs from the last
  state the player confirmed. A position update takes about 4.4 bytes. See
  `docs/reference/replicated-state.md`.
- Replicated state benchmark and a chart for it, and a section 6 on the benchmarks page. It does not reach its
  speed goals yet (about 5.8 million updates per second on one thread against 10 million); the numbers and
  what is left are in record 0009.
- Architecture decision record 0009 (replicated state).
- `EntityTable::Config()`.
- Relevancy engine (`RelevancyEngine`): decides which entities each player sees, from the type of entity
  (spatial range, always relevant, owner only), with a hysteresis margin, several observers per player,
  inclusion and exclusion groups, and a short id per entity on each connection. See
  `docs/reference/relevancy.md`.
- `SpatialGrid::ForEachInSphere`, a query that allocates nothing and hands over the stored position.
- Relevancy benchmark (main and smaller scenario), a chart for it, and a section 5 on the benchmarks page.
  It meets its cost goals; the numbers are on the benchmarks page and the design is in record 0008.
- Architecture decision records 0006 (relevancy by entity type), 0007 (the first relevancy version) and 0008
  (incremental relevancy, which replaces 0007).
- `SpatialGrid::ForEachInSphereOfType` and an optional record of the changes made to the grid
  (`SetRecordChanges`, `Changes`, `ClearChanges`). Cells now group their entities by type.
- Benchmarks page with charts (`docs/benchmarks.md`) and a script to regenerate them (`tools/make_charts.py`).
- Source of every benchmark in `bench/`: the data core acceptance benchmark, the comparison with a
  general-purpose ECS, the comparison with Godot nodes, and the baseline of Godot's built-in replication.
- Data core: `EntityId`, paged `EntityTable`, `TypeRegistry`, `ThreadPoolJobSystem`, `CommandBuffers`,
  `SpatialGrid` and `TickLoop` (see `docs/reference/core.md`).
- Integration and determinism tests, and an acceptance benchmark (`tessera_net_bench`).
- Architecture decision records 0004 (per-type paged tables) and 0005 (entity identification).
- Project skeleton: CMake build, presets for Windows and Linux, a minimal test runner, and the
  documentation structure.

### Changed
- The goal for the time of the network phase is now written by the entities that move in a tick: 3.3 ms on one thread
  and 1 ms with eight workers at 1,000 moving entities (a reference load), limits that say not to get worse at 2,985,
  10,000 and 33,333, and 3.3 and 1 ms kept as the long-term goal at 33,333. See record 0012.
- The server marks what changed and applies the players' confirmations on the workers instead of on one thread.
  Both used to take a share of the phase that no number of workers could shrink; with eight workers each now takes
  about 0.5 ms instead of 2.1 and 1.6. Measured before and after in the same session on a busy machine, the phase
  went from 11.8 ms to 8.7 ms with eight workers; with one thread it stays at about 31.5 ms, since there is nothing to
  share. The confirmations of the acks read in a tick are now queued while the transport is read and applied together
  when the reading ends (`ReplicationEngine::QueueConfirm` and `ApplyQueuedConfirms`; `Confirm` still applies at
  once), so the connect and disconnect callbacks do not yet see them. The times of the earlier entries below were
  taken on a quieter machine. The network benchmark's limit for eight workers is now 16 ms.
- `tools/bench_compare.ps1` runs two builds of the network benchmark one after the other and prints the median
  and the range of each, for machines that are busy with other work.
- Relevancy tests the reach of a change while it gathers the changes filed near a player's observers, and sorts
  only those within reach, instead of sorting everything it gathered and checking the distance afterwards. The
  events it produces are the same. In the network benchmark, measured before and after on the same day, the phase
  went from about 42 ms to about 29 ms on one thread and from about 12 ms to about 10 ms with eight workers. The
  main relevancy benchmark, where only 700 entities move, changes little (about 0.8 ms to 0.7 ms on one thread,
  0.24 ms with eight workers).
- The relevancy engine now keeps an anchor for each observer and does a full look around a player only when an
  observer has moved `observer_tolerance` (4 m by default) from it; otherwise it reconsiders only the entities
  that changed nearby. A tick in the main benchmark scenario went from 15.4 ms to 1.03 ms on one thread and from
  2.13 ms to 0.33 ms with eight workers. `RelevancyConfig::recalc_interval_ticks` is removed; new settings are
  `observer_tolerance` and `max_reanchors_per_tick`. The engine takes the grid and the groups as non-constant
  references and must be the only engine on its grid.
- `SpatialGrid` cells now store each entity's position next to its id, so queries no longer look every
  entity up in a hash table. Queries return the same results; a query over 11,600 entities went from about
  1.9 ms to about 0.1 ms (measured with the first version of the relevancy benchmark).
