# server

The dedicated server, as a library plus a small example program. No dependency on the Godot engine. The reasons for
this shape are in [record 0014](../docs/adr/0014-the-server-as-a-library-plus-an-example.md), and the full guide is the
section "Running a server" of the [networking reference](../docs/reference/networking.md#running-a-server).

- `tessera_server` (this folder, `include/` and `src/`): the settings (`ServerConfig`), the interface your game
  implements (`IGameLogic`), the host that runs the tick loop and stops cleanly (`ServerHost`), and a logger with an
  optional summary line.
- `tessera_example_server` (`example/`): a small game, entities that walk and bounce, on a real UDP port over ENet. It is
  the model for your own `main`. Started with `--players`, it also makes one entity for each connected player and moves
  it with the input the player sends.

## Building

Both are off by default. The library needs only the core:

```powershell
cmake --preset windows-msvc-server
cmake --build --preset windows-msvc-server-release
```

The example program also needs ENet, which CMake downloads on the first configure:

```powershell
cmake --preset windows-msvc-enet
cmake --build --preset windows-msvc-enet-release --target tessera_example_server
```

On Linux the presets are `linux-server-release`, `linux-server-debug`, `linux-enet-release` and `linux-enet-debug`
(CMake 3.21+, Ninja, GCC 11+ or Clang 14+ with libstdc++). It was built and tested locally on Windows with MSVC and in
an Ubuntu 24.04 container with GCC 13 and Clang 18. The CI workflow builds and tests on Ubuntu and on Windows; the badge
in the [README](../README.md) shows how its latest run went.

## Running the example

```powershell
./build/windows-msvc-enet/server/Release/tessera_example_server.exe --port=7777 --tick_rate=30
./build/windows-msvc-enet/server/Release/tessera_example_server.exe --config=server.cfg --log_level=debug
```

With `--players` the example makes one more entity for each player that connects (entity type 2, with a position and the
id of the connection that owns it), starts it near the middle of the world, and moves it with the input it receives: two
bytes, the axis along x and the axis along z, each from -127 to 127. A value outside that range is cut, the speed is at
most 8 meters per second, and a player that sends nothing for half a second stops. A client then has to describe type 2
as well, or the server refuses it, because the schema does not match. Without `--players` nothing changes.

Each state buffer carries the newest input of the player that the state reflects, so that a client can predict its own
entity (see [Prediction and reconciliation](../docs/reference/networking.md#prediction-and-reconciliation)). The state of
a tick is made before the network phase reads that tick's inputs, so the number is the one read by the phase before; a
game that simulates before it calls `ReplicationServer::Update` (as `ServerHost` does) gets this for free. A player that
sends input while none of its entities changes (it stands still, or pushes against a wall) is sent a buffer with only the
header, a few bytes, each time the number moves. For the prediction to match, the game should handle one input for each
tick of the server and keep the same movement rule on the client.

```powershell
./build/windows-msvc-enet/server/Release/tessera_example_server.exe --players
```

Stop it with Ctrl+C (SIGINT or SIGTERM on Linux). It finishes the tick in progress, hands what is pending to the network
and exits with 0. A bad setting exits with 2 and a message that names the key; a port that is in use exits with 1.
`--help` lists the settings.

## Settings

A file of `key=value` lines (`#` starts a comment) named with `--config=<path>`, and `--key=value` arguments, which win
over the file. A key that is unknown or given twice in one source, a value that is not a plain number and a value out of
range stop the server before it starts.

| Key | Meaning | Range | Default |
|---|---|---|---|
| `port` | UDP port to listen on | 1 to 65,535 | 7777 |
| `max_players` | Players at once (the example takes at most 4,095, ENet's limit) | 1 to 65,535 | 128 |
| `tick_rate` | Ticks per second | 1 to 1,000 | 30 |
| `threads` | Threads for parallel work, the main one included | 1 to 256 | 1 |
| `shard_id` | Number written into every entity id | 0 to 4,095 | 0 |
| `log_level` | `debug`, `info`, `warn` or `error` | | `info` |
| `summary_interval` | Seconds between summary lines (tick, players, message bytes per second, as `ITransport::Stats()` counts them, not ENet wire bytes); 0 turns them off. A `pace` line follows each summary: ticks per second, the longest gap between ticks and how many ticks came late | 0 to 3,600 | 0 |

## Writing your own server

Copy `example/` and change three things. Write a class that implements `IGameLogic` (`DescribeWorld` says which
properties are replicated and who sees what, `OnStart` makes the tables and entities, `OnTick` simulates and hands the
changes to `Refresh`; `OnPlayerInput` receives what a client sent with `SendInput`, in order and once, and the bytes are
not to be trusted: check their size and their range, as the example does). Put `context.shard_id` in the `TableConfig` of each of your tables. And keep the shape of `main`:
`ResolveConfig`, a transport, a `ServerHost` around your game, `Run()`. Callbacks must not throw.

The example does not write its replicated properties by hand: they are in `example/example_schema.json`, and the build
makes `example_schema.hpp` from that file (the columns, the constants, and the functions that add the types and make the
tables) with the `tessera_schema` tool, which the server build also builds. To do the same in your game, read
[Describe your entities once](../docs/guides/describe-your-entities-once.md) and see the
[schema file reference](../docs/reference/schema-file.md).
