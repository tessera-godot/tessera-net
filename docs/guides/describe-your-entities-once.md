# Describe your entities once

Your server and your Godot client both have to know what an entity is: where it stands, how much health it has, which
loot a crate holds. If you write that twice, once in C++ and once in GDScript, the two copies drift apart and the first
sign is a client that reads wrong values. Here you write it once, in a JSON file, and your build makes the C++ for the
server and the GDScript for the client from it. When the file changes, both change together.

This page goes through the small project in [`examples/game-schema`](../../examples/game-schema/README.md), which is
there to be copied. A test of this repository builds it as a project of its own (it takes about a minute, so it is off
unless you configure with `-DTESSERA_TEST_SCHEMA_PROJECT=ON`), and another test checks every block of code and output in
this page against the files of the example, so what you read here is what those files hold.

## What you need

- CMake 3.21 or newer and a C++20 compiler.
- This repository in a folder of your project (a git submodule or a copy). It is not installed anywhere, and there is no
  `find_package` for it: your `CMakeLists.txt` adds the folder.
- For the client, Godot 4.5 or newer with the extension of this repository loaded (see
  [Using the client in Godot](using-the-client-in-godot.md)).

## 1. Write the schema file

The file lists your entity types, and for each one the properties that are sent to the clients, in the order they are
sent. This is the whole file of the example, with a monster and a crate:

<!-- source: examples/game-schema/schema.json -->
```json
{
  "format_version": 1,
  "types": [
    {
      "type": 1,
      "name": "monster",
      "note": "Walks around and attacks players.",
      "properties": [
        {"name": "position", "kind": "position", "step": 0.01, "range": 1000.0, "note": "In meters."},
        {"name": "health", "kind": "integer", "min": 0, "max": 100, "signed": false},
        {"name": "enraged", "kind": "flag"}
      ]
    },
    {
      "type": 2,
      "name": "crate",
      "note": "Stays where it is, and holds one kind of loot.",
      "properties": [
        {"name": "position", "kind": "position", "step": 0.01, "range": 1000.0},
        {"name": "loot", "kind": "choice", "count": 4, "note": "Which of four kinds of loot."}
      ]
    }
  ]
}
```

Each type has a number (the same number on the server and in the client), a name and its properties. A property has a
name and one of six kinds: `position`, `angle`, `integer`, `flag`, `mask` and `choice`, each with the numbers it needs
(a position needs a `step` and a `range`, an integer a `min` and a `max`). A `note` is a remark that is copied into
the generated code as a comment. The [schema file reference](../reference/schema-file.md) lists every field, the rules
for names and the limits.

## 2. Check it

The tool `tessera_schema` is built together with the server (and with `-DTESSERA_BUILD_SCHEMA_TOOL=ON` on its own). It
reads your file the way the server does and says what is wrong, with the line and a suggestion, before you build anything:

<!-- shell -->
```text
tessera_schema check examples/game-schema/schema.json
```

When the file is fine it says how many types there are and the hash of the schema:

<!-- output: check examples/game-schema/schema.json -->
```text
examples/game-schema/schema.json: OK, 2 types, hash 0x3b095e13c24c1234
```

## 3. Generate in your build

Three lines of your `CMakeLists.txt` say where this repository is, bring it in and switch the tool on, and one call asks
for the files:

<!-- source: examples/game-schema/CMakeLists.txt -->
```cmake
set(TESSERA_NET_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "The folder of the tessera-net repository")
...
set(TESSERA_BUILD_SCHEMA_TOOL ON CACHE BOOL "" FORCE)
add_subdirectory("${TESSERA_NET_DIR}" tessera-net)
...
tessera_schema_generate(game_schema
                        SCHEMA schema.json
                        CPP generated/game_schema.hpp
                        NAMESPACE game
                        GDSCRIPT godot/game_schema.gd
                        CLASS GameSchema)
```

The function needs the tool, so the first line has to come before the call. `SCHEMA` is your file. `CPP` is the header
for the server, and `NAMESPACE` is the C++ namespace of what is in it. `GDSCRIPT` is the script for the client, and
`CLASS` is its `class_name`. Give `CPP`, `GDSCRIPT` or both; `NAMESPACE` goes with `CPP` and `CLASS` with `GDSCRIPT`, and
each can be left out to take the tool's default. A call that is put together wrong (an option missing, given twice or
unknown, or a schema file that is not there) stops the configure with a message that says what to change. The values
are checked by the tool when it runs, which is in the build: a `NAMESPACE` such as `std` or a `CLASS` such as `Node`
passes the configure, and the build stops with the message of the tool.

A relative path means a different folder for each option, because the files are different:

| Option | A relative path is read from | Why |
|---|---|---|
| `SCHEMA` | the folder of your `CMakeLists.txt` | the schema file is yours, and is kept in the repository |
| `GDSCRIPT` | the folder of your `CMakeLists.txt` | the script belongs in the folder of your Godot project |
| `CPP` | the build folder | the header is made by the build, and is not kept |

The call makes three things:

- `game_schema`, a library with no code of its own that carries the folder of the header and the core library. Link it to
  what includes the header.
- `game_schema_generate`, which writes the header when the schema file changes.
- `game_schema_gdscript`, which writes the script every time you build. The tool does not write a file again when the
  bytes would be the same, so Godot does not import the script again for nothing. It is a target of its own, and not an
  output of a build rule, because `clean` deletes the outputs of build rules, and your script is a file you keep.

## 4. Use it in the server

Link `game_schema` to your server and include the header. The code it makes has one table of columns for each type,
a function that adds the types to a `ReplicationSchema`, and a function that makes the table of a type:

<!-- source: examples/game-schema/main.cpp -->
```cpp
#include "game_schema.hpp"
...
int main() {
    tessera::net::ReplicationSchema schema;
    std::string error;
    if (!game::AddGeneratedTypes(schema, &error)) {
        std::fprintf(stderr, "the schema was refused: %s\n", error.c_str());
        return 1;
    }
...
    const auto monsters = game::MakeMonsterTable(1);
    const tessera::net::EntityId id = monsters->Create();
    const auto where = monsters->Find(id);
    if (!where) {
        std::fprintf(stderr, "the monster was not found in its table\n");
        return 1;
    }
    auto& columns = monsters->Columns(where->page);
    columns.health[where->slot] = 100;
    monsters->MarkDirty(id);
```

The names come from your file: the type `monster` gives `MakeMonsterTable` and `MonsterColumns`, and its property
`health` gives the column `health`. The [schema file reference](../reference/schema-file.md#the-generated-header) lists
all of them.

A table is only data. To run a game on it, with players that connect and a tick that moves things, you use the server
library as well: `tessera_server`, which holds the `IGameLogic` that your game implements and the `ServerHost` that
calls it (in `server/include/tessera/server/`). It is built when you switch on `TESSERA_BUILD_SERVER`, which switches the
schema tool on too, so it takes the place of `TESSERA_BUILD_SCHEMA_TOOL`. The [snake example](../../examples/snake/README.md),
which is a game and not only a table, does it in the lines before `add_subdirectory`:

<!-- source: examples/snake/CMakeLists.txt -->
```cmake
set(TESSERA_BUILD_SERVER ON CACHE BOOL "" FORCE)
if(SNAKE_WITH_ENET)
    set(TESSERA_BUILD_ENET ON CACHE BOOL "" FORCE)
endif()
add_subdirectory("${TESSERA_NET_DIR}" tessera-net)
```

ENet, which carries the packets over a real UDP port, is only fetched when `TESSERA_BUILD_ENET` is on (that also builds
the programs of `bench/head-to-head`), so a game that is only tried in memory does not need it. If ENet is already on your
disk, point the build at that copy and nothing is downloaded:

<!-- shell -->
```text
cmake -S examples/snake -B build/snake -DSNAKE_WITH_ENET=ON -DFETCHCONTENT_SOURCE_DIR_ENET=<folder of ENet> -DFETCHCONTENT_FULLY_DISCONNECTED=ON
```

If you build with the sanitizers (`-DTESSERA_SANITIZE=address,undefined`, for instance), this repository builds its own code
with them, and only its own: the targets of your project need the same options, or the two will not link. The snake
example repeats them:

<!-- source: examples/snake/CMakeLists.txt -->
```cmake
if(TESSERA_SANITIZE)
    add_compile_options(-fsanitize=${TESSERA_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=${TESSERA_SANITIZE})
endif()
```

## 5. Use it in Godot

The script is written into the folder of your Godot project. The `godot/` folder of the example stands for it: there is
no `project.godot` in it, so copy the script to your project, or point `GDSCRIPT` at a folder that has one. Open the project once in the
editor, or run `godot --headless --path <folder> --import`: Godot reads the `class_name` and loads the extension then,
and until it has, a script that writes `GameSchema` fails with `Identifier "GameSchema" not declared in the current
scope`. After that the client takes its description from the class (the demo of this repository does the same with
its own class, `ExampleSchema`):

<!-- source: examples/godot-client-demo/main.gd -->
```gdscript
	client.schema = ExampleSchema.create()
```

This is what the script of the example has, in short:

<!-- source: examples/game-schema/godot/game_schema.gd -->
```gdscript
class_name GameSchema
extends RefCounted
...
const HASH: int = 4254034761985298996
...
const TYPE_MONSTER := 1
...
const TYPE_CRATE := 2
```

`TYPE_MONSTER` and `TYPE_CRATE` are the type numbers of your file, `create()` makes the `TesseraSchema` with every type
described, and `HASH` is the fingerprint of the whole file. It is a signed 64-bit integer, so it can be negative. The
script only loads when the extension is loaded, because `TesseraSchema` is a class of the extension.

## 6. A game with several kinds of entity

The small example has one table to show the pieces. A game has several, and the [snake example](../../examples/snake/README.md)
has four in one file: `head`, `segment`, `food` and `blip`. This is what it does that the small example does not.

**An entity is made and removed in three calls, in an order.** When an entity that lives in the world is made, it gets a
row in its table, a place in the grid, and a message to the relevancy engine; when it goes, it leaves the grid, then the
table, and then the relevancy engine is told. Nothing warns you when one of the calls is missing. The snake example keeps
the three in two small functions, used for the heads, the segments and the food, so that these cannot forget one (the blip, which is
not in the grid, is made and removed by hand, with the two calls it needs):

<!-- source: examples/snake/server/game.cpp -->
```cpp
    table.MarkDirty(*id);
    context.grid.Insert(*id, position.x, 0.0f, position.z);
    context.replication.Relevancy().OnEntityCreated(*id);
...
template <class Table> void DestroyIn(Table& table, tessera::server::ServerContext& context, EntityId id) {
    context.grid.Remove(id);
    table.Destroy(id);
    context.replication.Relevancy().OnEntityDestroyed(id);
}
```

**Entities are made and removed at the start of the tick.** The callbacks of the game (a player came, a player went, an
input arrived) run while the host is busy, so they only write down what happened. The snake example does what the
callbacks asked, and everything that changes which entities exist, at the start of `OnTick`:

<!-- source: examples/snake/server/game.cpp -->
```cpp
void Game::OnTick(double dt_seconds) {
    // 1. What the callbacks queued: players that came and went. The entities are made and removed in this
    // function (the ones of the snakes that were born or died, after the step of the world below) and never
    // in a callback.
```

**Something that everybody sees.** By default a player is sent what is near its own head. A dot for every snake, for a
minimap or a scoreboard, has to reach everybody wherever it is, so its type is `AlwaysRelevant`. Such an entity is never
put in the grid: it only tells the relevancy engine that it exists, and that it is gone. It is not free, because every
player is sent every such entity, so keep the property of a type like this coarse (the `blip` has a step of 4 m, which is
what makes it change rarely) and the number of them small. The measuring program of the example, `examples/snake/measure`,
says what it costs.

<!-- source: examples/snake/server/game.cpp -->
```cpp
    // Everybody sees every blip, where it is, so the blip does not use the grid (its entity is never put in
    // it): the minimap shows the whole world, and so does the scoreboard.
    setup.relevancy.types[schema::kBlipType] =
        tessera::net::TypeRelevancy{tessera::net::RelevancyMode::AlwaysRelevant, 0.0f, 0.0f};
```

**A name is a number.** The schema has no kind for text, and the game has no message of its own: the only thing a client
sends to the server is the input of each tick. The snake example sends the name of the player in the bytes of the input, after the
byte that says where to turn, and shows it to the others as an integer property of the blip, with six bits for each
character and room for ten. The size of that integer is the one of the `name` property:

<!-- source: examples/snake/schema.json -->
```json
        {"name": "name", "kind": "integer", "min": 0, "max": 1152921504606846975, "signed": false, "note": "Up to 10 characters, 6 bits each; 0 means no name."}
```

The conversions between the text and the number are a few lines on each side, in `examples/snake/rules/name.hpp` and in
`examples/snake/godot/snake_logic.gd`, and a test checks that both give the same numbers. Six bits hold 64 values, and the value 0 is kept free
to end a name, so the alphabet has 63 symbols: the letters, the digits and the underscore. An input is not reliable, so the client of the example keeps
sending the name until the blip it is shown on has it.

**An angle, and a client that predicts a curve.** The head of a snake has a `heading` of the kind `angle`. A snake that
turns cannot be predicted from its position alone, so the client of the example gives `set_prediction` both names, and its
rule turns the heading before it moves the head, in the same order as the server does:

<!-- source: examples/snake/godot/main.gd -->
```gdscript
		if client.set_prediction(id, PackedStringArray(["position", "heading"]), SnakeLogic.predict) != OK:
```

**A client does not know the type of an entity.** `get_snapshot` and `get_property` give properties by name, and no call says
whether an entity is a head or a blip. The example looks at which properties an entity has, once, when it appears, and a
type that has no position to move (the food, the blip) is read with `get_property`:

<!-- source: examples/snake/godot/snake_logic.gd -->
```gdscript
static func kind_of(client: TesseraClient, id: int) -> int:
	if client.get_property(id, "name") != null:
		return KIND_BLIP
	if client.get_property(id, "value") != null:
		return KIND_FOOD
	if client.get_property(id, "heading") != null:
		return KIND_HEAD
	if client.get_property(id, "owner") != null:
		return KIND_SEGMENT
	return KIND_UNKNOWN
```

## When the hash does not match

Both sides compute the same fingerprint from the same file: `kSchemaHash` in the header, `HASH` in the script. The client
sends it when it connects, and a server whose schema has another one refuses the client. The client goes to the state
`REJECTED`, the `rejected` signal fires, and `get_rejection()` says that the schema is not the same and what to compare
(see [When something goes wrong](using-the-client-in-godot.md#when-something-goes-wrong)).

To see which side is old, ask the tool for the hash of the file you have and compare it with the other two. The tool
prints it as an unsigned number in hexadecimal, and the script holds the same number as a signed integer, so a hash
that starts with `8` or higher shows up negative in GDScript:

<!-- shell -->
```text
tessera_schema hash examples/game-schema/schema.json
```

<!-- output: hash examples/game-schema/schema.json -->
```text
0x3b095e13c24c1234
```

## Keep the committed files current

There are two ways to work, and you can pick one for each file.

**The build writes the file and you commit it.** `GDSCRIPT` is written on every build, so after a change in the schema
file the script in your repository is changed by the build, and the change shows up in `git status`. In your own CI,
build and then check that nothing is left changed:

<!-- shell -->
```text
git diff --exit-code
```

**The file is yours and a test guards it.** `tessera_schema_check_test` registers a test for `ctest` that compares a file
you keep with what the tool makes from the schema now, and fails when they differ. It writes nothing. This repository
uses it for the script of its demo:

<!-- source: tests/schema/CMakeLists.txt -->
```cmake
tessera_schema_check_test(tessera_schema_demo_check
                          SCHEMA ${PROJECT_SOURCE_DIR}/server/example/example_schema.json
                          GDSCRIPT ${PROJECT_SOURCE_DIR}/examples/godot-client-demo/example_schema.gd
                          CLASS ExampleSchema)
```

It takes the same options as `tessera_schema_generate`, and every relative path is read from the folder of your
`CMakeLists.txt`, since the files are yours. Use it for a file that your build does not write, because a build that
writes the file first would always leave it in agreement.

The same check by hand is `generate --check` with the arguments you would give to `generate`:

<!-- output: generate --check --gdscript examples/game-schema/godot/game_schema.gd --gdscript-class GameSchema examples/game-schema/schema.json -->
```text
examples/game-schema/godot/game_schema.gd: up to date
```

The exit code is 0 when every file is what the schema makes, 1 when one is different or missing (the message says which,
and prints the command that makes them again) or when the schema file is wrong, 2 for a wrong command line, and 3 for a
file that cannot be read, the schema file included. When two of these happen together, 3 is the one you get.

One more thing for the files you keep: the tool always writes lines that end in LF, so tell git not to turn them into
CRLF on Windows. This is the line of the example in `.gitattributes`:

<!-- source: .gitattributes -->
```text
examples/game-schema/godot/game_schema.gd text eol=lf
```

Without it, a checkout with `core.autocrlf` would make the script differ from what the tool writes, and the check would
say so, with a note that only the line endings differ.

## What has been tried

The example was built as a project of its own, with the repository added as a folder, on Windows with Visual Studio 2022,
and in an Ubuntu 24.04 container with GCC 13 and with Clang 18, using Ninja. In each of them the script it writes was the
same as the one in the repository, and the check said the files were what the schema makes, before and after a change
in the schema file. The script of the demo was loaded by a headless Godot 4.7.2, as described in
[Using the client in Godot](using-the-client-in-godot.md). All of it was tried on one machine; other generators and
compilers have not been tried.

## What does not exist yet

- Installing the library, or `find_package`: you add this repository as a folder of your project.
- Binaries to download for the tool: you build it, with the project.
- A way to move from one version of a schema to another. The hash only tells that two schemas differ.
- A way to make the ids of entities unique across several server processes.
- Kinds of property beyond the six above.
