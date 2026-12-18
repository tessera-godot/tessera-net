# Snake

A multiplayer snake game, written the way a game would use this repository: the entities are described once in
`schema.json`, and the C++ and the GDScript come from it while the project is built (see
[Describe your entities once](../../docs/guides/describe-your-entities-once.md)). The snakes move on a flat world, eat
food to grow, and die when a head runs into the body of another snake or out of the world. Two heads that meet kill
each other, and running into your own body does not kill. A snake that dies turns into food where it was, and a new
one comes a moment later. The world keeps a limited amount of food: when there is more, the oldest goes.

The snakes grow as they eat. The head and the body get wider with the score, from a radius of 0.5 m for a new snake to
2 m for one with a thousand points, and it is the radius of each snake that counts when a head runs into a body, when two
heads meet, when a head reaches a piece of food, and at the wall of the world. The food that a dead snake leaves is bigger,
shines, and has the color of the snake, for about twenty seconds; then it is food like the rest, with the same points, in
the same place.

There is a Godot client, in `godot/`. It shows the arena from above, with the snakes as chains of circles, your score and
length, a leaderboard of the ten highest scores, a minimap of the whole world, and a screen where you type the name that
the other players see. Your own snake moves at once (the client guesses where the server will put it, and the server
corrects the guess); the rest is shown a few ticks in the past, smoothed between two states of the server.

## Play it

You need Godot 4.5 or newer, a C++ compiler, CMake, and the extension of this repository. These are the commands for
Windows and PowerShell, from the root of the repository. The paths to the Godot executable and to the folder of
godot-cpp are the ones to change.

    # 1. The extension (Debug), once: the Godot project loads it from build/windows-msvc-extension-debug.
    cmake --preset windows-msvc-extension-debug -DFETCHCONTENT_SOURCE_DIR_GODOT_CPP=<folder of godot-cpp>
    cmake --build --preset windows-msvc-extension-debug --target tessera_net_godot

    # 2. The snake server, which needs ENet (the first configure fetches it; see the guide to use a copy you have).
    cmake -S examples/snake -B build/snake -G "Visual Studio 17 2022" -A x64 -DSNAKE_WITH_ENET=ON
    cmake --build build/snake --config Release --target snake_server

    # 3. Let Godot read the project once (the first import can end in a crash; run it again if it does).
    $godot = "<path to the Godot executable>"
    & $godot --headless --path examples/snake/godot --import

    # 4. Play: the server in one terminal, then two clients side by side.
    build/snake/Release/snake_server.exe --port=7777 --bind=127.0.0.1
    & $godot --path examples/snake/godot --resolution 960x540 --position 0,40 -- --port=7777
    & $godot --path examples/snake/godot --resolution 960x540 --position 960,40 -- --port=7777

W, A, S and D, or the arrow keys, are directions on the screen, whichever way the snake is looking: W is up, S is down, A is
left and D is right, and two keys together make a diagonal. The snake turns the short way towards the direction you ask for, and
a snake that is told to go back the way it came turns to its right. With no key down, move the mouse and the snake turns towards
the pointer; press a direction key and the keys take over again. A snake that is asked for nothing goes straight. The client asks for a name when it starts and remembers it in
`user://snake.cfg`, which two clients on one machine share; `--name=Ana` skips the screen and does not remember the name,
so two clients can have two names. Other arguments: `--host=`, `--port=`, `--turn=left` or `--turn=right` (a turn that
never changes, for trying things without a keyboard) and `--stats` (a line a second about the connection, in the
console; see "Reading the numbers"), and `F3` shows the same on the screen. The client has the code of the demo that tries again on its own when the connection drops, as a new player; it has not been tried from end to end.
On Linux the steps are the same, with the presets `linux-extension-debug`, the target `snake_server` and the
`godot` of your system.

The `.gdextension` file of the project points at the libraries that those presets build, in `build/` at the root of this
repository (`../../../build/...`). If you copy the project somewhere else, change the paths in it.

To tune the game, edit the numbers in `rules/rules.hpp` (speed, how fast a snake turns, how many points make a segment,
how much food there is and its limit, how long a dead player waits) and build `snake_server` again. The client copies
eleven of them, because it has to guess the movement of your snake, draw each snake as wide as the server counts it, and
place the world on the minimap: `speed`, `turn_rate`, `spacing`, `points_per_segment`, `max_segments`, `max_radius_scale`,
`radius_full_score`, `max_view_scale`, `segment_radius`, `head_radius` and `half_size`, at the top of `godot/snake_logic.gd`. Change those in both places; a test of the client reads them from
`rules.hpp` and fails if they differ. The numbers of the rules do not change the schema, so the client does not need
anything else. A change in `schema.json` is different: the build writes `godot/snake_schema.gd` again, commit it with the
change, and let Godot read the project again (step 3).

How the snakes grow is in three of those numbers. `max_radius_scale` (4) is how many times wider a snake of full size is
than a new one, `radius_full_score` (1024) is the score where it stops growing, and in between the radius follows the square
root of the score, so the first points count most. `dropped_food_ticks` (600, which is twenty seconds at 30 ticks a second)
is how long the food of a dead snake stands out; the client does not copy it, because the server tells it when a piece
stops standing out. To see a fat snake without eating a thousand pieces, put `radius_full_score` at 60 in `rules.hpp`
and in `snake_logic.gd`, build `snake_server` again and start it again, and put the number back afterwards.

A snake that has grown could see further, too, and `max_view_scale` is how much further: 1.5 would show it a window 69 m
by 39 m instead of 46 m by 26 m, by giving the server up to four places to look from around the head, and the camera
would move away to match. It is 1, so that nobody sees further, because on the machine where we measured it the server's
tick took longer than its time with many large snakes (the numbers and the command are in
[the known gaps](../../docs/known-gaps.md)). To try it, set the same number in `rules.hpp` and in `snake_logic.gd`. The rules refuse a number above 2: the four
places that the server looks from cover a window up to twice the size of the camera's, and a larger one would have gaps in
the middle.

## Reading the numbers

`--stats` prints one line a second, and `F3` shows the same on the screen with one group to a line. The numbers below only show the
shape of it:

    stats: alive, heads 3, segments 40, food 12, blips 3, own head 17, name Ana, fps 60 | ping avg 48 ms, worst 95 ms, lost 2 (120 samples) | smoothing stalls 4, gap_holds 9, resyncs 1, lag 2.1 ticks | prediction active, last_error 0.012, angle_error 0.034, reconciliations 3600, snaps 0 | heads delay target 3 ticks, lateness 41 ms, shown 3.4 ticks, extrapolating 0.0, stalls 1, rewinds 0

- **ping** is how long it takes from sending an input to the state that shows the server has used it. The client of the framework
  measures it (`get_input_round_trip()`, see [the guide](../../docs/guides/using-the-client-in-godot.md#know-how-the-network-is-doing)),
  and the game only shows the numbers; there is nothing for it in the schema. It is the time on the network both ways plus the time the server takes to get
  to the input: one tick or two (33 to 66 ms at 30 ticks a second). It is never close to zero, even with the server on the same machine. `avg` and
  `worst` are over the last 120 round trips (about four seconds). `lost` counts the inputs that were sent while the server had been silent about the
  inputs for two seconds or more, counted once for each input sent, so it grows by about 30 for every second of a longer silence (it is not a count of
  lost packets). There is no ping until an input has come back. The schema of the example changed when this moved to the framework, so the client and
  the server have to be built from the same commit: a server built before it refuses a client built after it, and the other way round.
- **smoothing** is about the bodies of the other snakes (and food and the rest), which are drawn a few ticks in the past and blended
  between two states of the server, 2 to 8 ticks (about 66 to 266 ms) behind the newest one, the delay that the framework picks from how late the states come (`set_interpolation(2, 2.5, 8)`). `lag` is how many ticks behind the newest state they
  are. `stalls` counts the times the client had to wait for a state that had not arrived, `gap_holds` the times two states were too far
  apart in time to be blended, and `resyncs` the times it jumped forward to catch up. The meaning of each is in
  [the networking reference](../../docs/reference/networking.md). The heads of the other snakes are not in this group: they have their own.
- **heads** is the clock that the heads of the other snakes are drawn by. `delay target` is the delay that the framework keeps for the others, from 2 to 8
  ticks, following how late the states come, `lateness` how late the last state was compared with the fastest of the last 10 seconds, and `shown` the delay in use. `extrapolating` is how many ticks past the last state a head is
  being drawn, because no newer one has come. `stalls` counts the times it got to the limit, and `rewinds` the times the clock went back
  because the server had stopped and a head that was guessed ahead was not as far along.
- **prediction** is about your own snake, which moves at once and is corrected: `last_error` is the size of the last correction in
  meters, `angle_error` the same for the heading, in radians (the short way round, 0 to 3.14), `reconciliations` how many times the
  client compared its guess with a state of the server, and `snaps` the corrections that were too large to blend.

The server of the framework writes a line next to each summary line, with the same `--summary_interval` (`SNAKE_SUMMARY_INTERVAL` in the
image), and no line at all when that is 0. The numbers here only show the shape too:

    pace tps=29.97 worst_gap_ms=41.3 late=2

`tps` is how many ticks a second the server really ran in that interval, `worst_gap_ms` the longest time between the starts of two ticks,
and `late` how many ticks started more than one and a half periods (50 ms) after the one before. A server that keeps up says about 30,
about 33 and 0. The instant of a tick is taken at the end of its network phase, so a pause of the whole process shows up in the gap, and so
does a tick of the game that takes long to simulate. The time the game spends simulating by itself is not in the line. When `late` is above 0 at the
same time as the ping goes up, the server paused; with a normal `pace` and a high ping, it is the network.

## How the client hides a bad network

A server far away, or one that stops for a moment, shows in four places, and the client has a piece for each. None of them
makes the network better: they hide some of it, and each leaves something.

**The body of your snake** is laid along the path that your own head was drawn along, one segment every meter, and not where the
server last saw the segments (a round trip ago, which left the body two or three meters behind the head). Whether you hit
something is still decided by the server, so the body that you see can differ a little from the one it counts, and a correction of the head
stretches or squeezes the body for a moment.

**The correction of your head** is not applied at once: when the server disagrees with the guess, the difference fades out, and the
heading fades out with the position, the short way round. A small error takes `OWN_CORRECTION_SECONDS` (0.15 s) in `main.gd`, and a big
one, up to `OWN_SNAP_DISTANCE` (2 m) away, takes up to `OWN_CORRECTION_MAX_SECONDS` (0.4 s), in proportion; above the snap distance the head
jumps instead. It makes the corrections less visible, and the head takes longer to get to where it is guessed to be. The heading used to
change at once when the server disagreed, which showed as a small shake of the head when a turn ended, with the last inputs still on their
way. A pause of the network of 300 ms still ends with a larger step of your head than a quiet network does: the inputs pile up and the
server answers them together, and the fade only spreads the step out.

**The other heads** keep going, by the rule of the movement, for up to `MAX_EXTRAPOLATION_MS` (300 ms) when no new state arrives, and
when one does they slide to it. Their bodies follow the head by the same distance, and are not laid again. If it was the server that
stopped (it does not run the ticks that it missed), the heads that were guessed ahead come back a little when it starts again. The client
does not know the tick of a state and cannot see the states in the middle of a burst, so it works the tick out from how far a head
moved.

**The delay of the others** follows how late the states come, from 2 to 8 ticks, and is chosen by the framework (see `max_delay_ticks` in the
[guide](../../docs/guides/using-the-client-in-godot.md)): it goes up at once when the lateness grows and comes down slowly. The heads follow the same delay. A pause of the server of more than about 300 ms still shows as a stop of the others. A pause of the server of more than about 300 ms still shows as a stop of the others.

## What is here

- `rules/`: the rules, plain C++ with no network and no clock (`snake_rules`), and the codec of the names.
- `server/`: the game for `ServerHost` (`snake::Game`), and `main.cpp`, which runs it on a real port.
- `schema.json` and `godot/snake_schema.gd`: the schema, and the script that the build writes from it. The script is kept in
  the repository, and a test of this repository (`tessera_snake_in_a_project`, with `-DTESSERA_TEST_SCHEMA_PROJECT=ON`) fails if it is
  not what the build makes.
- `godot/`: the Godot project (`project.godot`, `main.tscn`). `main.gd` talks to the server, `snake_logic.gd` has the plain
  functions (the movement rule for the prediction, the names, the leaderboard, the size of a snake and of a piece of
  food), `body_trail.gd`, `correction.gd`, `head_track.gd` and `playout.gd` have the pieces of the previous
  section (plain scripts, tested without a network), and `world_view.gd`, `hud.gd`,
  `minimap.gd` and `menu.gd` draw. The functions for reconnecting come from the client of
  [`godot-client-demo`](../godot-client-demo/README.md), which is the place to start if you want a smaller example.
- `tests/`: tests of the rules and of the server with simulated players, which use the small test framework in the `tests/`
  folder of this repository (a project that copies this example takes that folder along, or its own framework), and
  `tests/godot/`, which runs the Godot project in a Godot without a window.
- `measure/`: a program that plays with bots and prints how long a tick takes and how much is sent.
- `deploy/`: a `Dockerfile` that builds `snake_server` into an image, a Compose file to run it (for example on Coolify), and the two
  small scripts the image uses to start the server and to check that its port is open.

## Build and test

The server side builds as a project of its own (the first configure needs no download):

    cmake -S examples/snake -B build/snake
    cmake --build build/snake
    ctest --test-dir build/snake -C Debug

(`-C Debug` is for generators with several configurations, such as Visual Studio; Makefiles and Ninja ignore it.) The rules are deterministic: the same seed and the same inputs
give the same world on the same platform and compiler (the tests compare two runs of one binary; the numbers can differ
in the last bit between systems).

`-DSNAKE_WITH_ENET=ON` also builds `snake_server` and a small terminal client, `snake_terminal`, which need ENet: the first
configure fetches it. Start `snake_server --port=7777`, then `snake_terminal --port=7777` (type `a`, `d` or `s` and Enter to
turn left, turn right or go straight; `--bot` lets the program play).

The client has two tests that use a Godot without a window. `tessera_snake_godot` is registered by this repository when
you configure the extension with `-DTESSERA_EXTENSION_GODOT=<path to a Godot executable that can run headless>`: it checks
that the script of the schema has the hash of the server's file, that the numbers copied from the rules are the rules',
and the plain functions and screens of the client. `snake_godot_play` plays the client against a real `snake_server` for
a few seconds, and checks that the name comes back on the blip and that the prediction followed the server; it is
registered by this project when you give `-DSNAKE_WITH_ENET=ON -DSNAKE_GODOT=<Godot executable>` and
`-DSNAKE_EXTENSION_BUILD=<the extension folder of a build of this repository>`, for example
`build/windows-msvc-extension-debug/extension`.

## Run it on a server

This is an early, unfinished framework. The server has **no authentication and no encryption**: anyone who can reach the
port can join, and the players see each other's names. It starts with an empty world, and starting it again throws the match
away. Use it for short tests with people you know, not as a public service.

The image is built from the source, on the machine that runs it, and it builds only the server (not the Godot client). The
build needs BuildKit (the default in Docker Desktop and in Docker 23 and later) and downloads packages and ENet, so that
machine needs internet. We built and ran the image with Docker on Windows
(`linux/amd64`) and played against it with the terminal client and with the Godot client; we have not run it on Coolify or on
a server of our own yet, and we have not tried `arm64`.

**With Docker only.** From the root of the repository:

    docker build -f examples/snake/deploy/Dockerfile -t snake-server .
    docker run --rm -p 7777:7777/udp snake-server

The `/udp` matters: without it Docker publishes TCP, and nothing can connect. The log goes to the standard output, and one line
a minute says how many players there are and how much is sent. The server is set with environment variables, all optional:

| Variable | What it is | Default |
|---|---|---|
| `SNAKE_PORT` | the UDP port inside the container | `7777` |
| `SNAKE_MAX_PLAYERS` | players at once | `128` |
| `SNAKE_THREADS` | threads for parallel work, 1 to 16 | `1` |
| `SNAKE_LOG_LEVEL` | `debug`, `info`, `warn` or `error` | `info` |
| `SNAKE_SUMMARY_INTERVAL` | seconds between the summary lines, 0 turns them off | `60` |
| `SNAKE_SEED` | the seed of the world, a whole number of up to 19 digits | `1` |

The most threads is 16, because the Compose file lets the container have 64 processes and threads (`pids_limit`); raise both
together if you need more. Arguments after the image name are passed to the server (`--stop-after=10`, say), but not the ones
above: those are set with the variables, and repeating one makes the server refuse to start. The speed of the game
(`tick_rate`) is refused, because the client copies 30 ticks per second.

The speed of the game and the rules are not settings: they are numbers in `rules/rules.hpp`, built into the server, and the
Godot client copies some of them. A value the server refuses (a port of `abc`, say) makes it print the name of the setting and
exit with code 2, and a Compose service then restarts over and over, so look at the logs if it does not come up.

**With Compose, or Coolify.** `deploy/docker-compose.yml` has one service that publishes `7777/udp` straight on the host (set
`SNAKE_HOST_PORT` to publish another port, for a host where 7777 is taken), runs
as a user without privileges on a read-only file system, and restarts by itself if the server exits. The reverse proxy of Coolify
is set up for HTTP by default, so the service has no domain and no proxy settings. On a machine with Docker Compose:

    docker compose -f examples/snake/deploy/docker-compose.yml up --build -d

In Coolify the steps are these. The image builds there with them, and we have played against it from outside, with two players
on different networks (about 270 ms of ping, and pauses of the server host of up to a few hundred milliseconds that the client
has to hide, see "How the client hides a bad network" above):

1. Add a new resource from the repository (public or private) and choose the Docker Compose build pack.
2. Set the base directory to `/examples/snake/deploy` and the Docker Compose location to `/docker-compose.yml`. Coolify runs
   Compose from the base directory and resolves the paths in the file from there, so the build context of the Compose file
   (two folders up) is the whole repository, which the build needs.
3. Do not give the service a domain. If 7777 is taken on the host, add the variable `SNAKE_HOST_PORT` with another port.
   Deploy, and look in the logs for `listening on port 7777` (the port inside the container).

If Coolify does not find the repository that way, the other route is the Dockerfile build pack: the Dockerfile at
`/examples/snake/deploy/Dockerfile`, base directory `/`, and `7777:7777/udp` in the ports mappings. We have not tried this route.

**The firewall** has to let `7777/udp` through in two places: the firewall of the server (`sudo ufw allow 7777/udp`, or what
your system uses) and, with many hosting providers, the firewall or security group in the provider's own panel, which blocks
everything by default. `docker ps` should show `0.0.0.0:7777->7777/udp`. UDP cannot be checked from outside with a plain
`nc`, so the real test is to connect a client from another machine.

**Connecting.** Use a client built from the same commit as the server, because the server and the client have to agree on the
schema. Use the address of your server instead of `203.0.113.10`:

    godot --path examples/snake/godot -- --host=203.0.113.10 --port=7777
    snake_terminal --host=203.0.113.10 --port=7777 --bot

**Stopping and logs.** `docker stop` sends SIGTERM; the server finishes the tick it is in, says `stopped` and exits with code 0.
It took under a second in our tries, with Docker Desktop on Windows. The same stop works outside Docker (SIGTERM
or SIGINT on Linux, Ctrl+Break on Windows, which is what the test of the server sends), and `snake_server --stop-after=<seconds>`
makes it stop by itself.

The container checks, every 30 seconds, that the server has a UDP socket open on its port. That tells that the server is
running and got as far as opening the port; it does not tell that the game is advancing or that the port can be reached from
outside, and Docker does not restart a container for failing it, so the connection from a client is the real test.

One server runs one match, with 128 players at most by default. How much load it takes was measured on a development machine,
not on a server: see `docs/known-gaps.md` and `measure/`.

## What has been tried

The server side was built and tested on Windows (Visual Studio 2022) and in a Linux container (gcc and clang). The two
Godot tests passed on Windows with Godot 4.7.2 and the Debug extension, and in the container with a Godot 4.7.2 built from
source (both tests, with gcc and with clang). A client without a window, the real server and a
dozen bots were run together on Windows, and a window was looked at in screenshots of the arena, the leaderboard, the minimap and
the name screen. The screen of the death was not seen in a window. One person has played it on Windows with the keyboard
and the mouse, and it worked; the feel of the turns, the size of the world and the amount of food are still starting values to tune.

The growth of the snakes and the food that stands out were tried in the tests (the rules, the server with simulated players, and
the plain functions of the client), with `snake_measure`, and in a Godot window against the real server with a dozen bots, where
screenshots showed the wide snakes, the pieces that stand out and the wider camera (the numbers of the rules were changed for
that run, so that the snakes were large at once). The moment when a piece stops standing out was not seen in a window, and nobody
has played with the growth yet: the sizes, the colors of the food, how the collisions with wide snakes feel, and the twenty seconds
are starting values to tune.

The server was built into an image and run in Docker on Windows, where a bot client and a Godot client without a window played against it, and `docker stop` ended it in under a second.
