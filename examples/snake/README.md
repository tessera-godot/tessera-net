# Snake

A multiplayer snake game, written the way a game would use this repository: the entities are described once in
`schema.json`, and the C++ and the GDScript come from it while the project is built (see
[Describe your entities once](../../docs/guides/describe-your-entities-once.md)). The snakes move on a flat world, eat
food to grow, and die when a head runs into the body of another snake or out of the world. Two heads that meet kill
each other, and running into your own body does not kill. A snake that dies turns into food where it was.

What is here:

- `rules/`: the rules, plain C++ with no network and no clock (`snake_rules`).
- `server/`: the game for `ServerHost` (`snake::Game`), and `main.cpp`, which runs it on a real port.
- `schema.json` and `godot/snake_schema.gd`: the schema, and the script that the build writes from it. The script is kept in
  the repository, and a test of this repository (`tessera_snake_in_a_project`, with `-DTESSERA_TEST_SCHEMA_PROJECT=ON`) fails if it is
  not what the build makes.
- `tests/`: tests of the rules and of the server with simulated players. They use the small test framework in the `tests/`
  folder of this repository, so a project that copies this example takes that folder along (or its own framework).
- `measure/`: a program that plays with bots and prints how long a tick takes and how much is sent.

Build and test it as a project of its own (the first configure needs no download):

    cmake -S examples/snake -B build/snake
    cmake --build build/snake
    ctest --test-dir build/snake -C Debug

(`-C Debug` is for generators with several configurations, such as Visual Studio; Makefiles and Ninja ignore it.) The rules are deterministic: the same seed and the same inputs
give the same world on the same platform and compiler (the tests compare two runs of one binary; the numbers can differ
in the last bit between systems).

`-DSNAKE_WITH_ENET=ON` also builds `snake_server` and a small terminal client, `snake_terminal`, which need ENet: the first
configure fetches it. Start `snake_server --port=7777`, then `snake_terminal --port=7777` (type `a`, `d` or `s` and Enter to
turn left, turn right or go straight; `--bot` lets the program play).

It was built and tried on Windows (Visual Studio 2022) and in a Linux container (gcc and clang). Nobody has played it with
a keyboard yet.
