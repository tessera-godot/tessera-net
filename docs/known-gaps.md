# Gaps we found while writing a game with it

The [snake example](../examples/snake/README.md) is a whole game on top of this repository: a server, the rules, and a Godot
client. Writing it showed what is missing or awkward. Each item says what the example did about it, and what the repository
could offer instead. Nothing here is a bug; these are the places where a game has to work around something.

1. **Positions have three axes, and the game has two.** The snake world is flat, so `y` is always 0 and still costs a few bits
   in every update. A `position2d` kind would save about half a byte of the four or so a record takes.
2. **There is no list of variable length.** The body of a snake is one entity for each segment, 20 to 60 of them for a player in
   the tests, each with its own id, position and owner. A list property would be one record.
3. **Making and removing an entity takes three calls, in an order**: the table, the grid and the relevancy engine, and the
   reverse when it goes. Nothing says when one is missing. The example keeps the three in two small functions.
4. **`IGameLogic` has no hook for the moment when the world may change its structure.** The example writes down what the callbacks
   ask for and does it all at the start of `OnTick`, which is a tick late.
5. **Something that everybody must see, wherever it is, is a type of its own.** The minimap and the leaderboard need a dot for every
   snake, so the example has a `blip` type that is `AlwaysRelevant`: every player is sent every blip, and the entity never goes in the
   grid. Its position has a coarse step (4 m), because a step belongs to the property and a coarse point cannot share the type of
   the fine one. It costs something with many players, and it is in the table below.
6. **There is no text, and no message of the game.** The name of a player has to get from the client to the others, and the schema has no
   kind for text, and the only thing a client sends is the input of each tick. The example puts the name in the bytes of the input
   (not reliable, so it is sent until the blip shows it) and shows it as an `integer` of 60 bits: ten characters of six bits.
7. **The client does not know the type of an entity.** `get_property` gives properties by name, so the example works the type out from
   which properties exist. A `get_entity_type(id)` would remove the guess.
8. **The client does not know why a snake died**, or how long the body of one out of range is. The screen of the death says that
   you died, and the length in the panel is worked out from the score.
9. **A movement that turns is predicted with its angle as well as its position.** That works: `set_prediction` takes both names, and the
   rule turns and then moves, as the server does. The test `snake_godot_play` prints what it saw (the corrections and the snaps)
   in a run against the server on one machine. It does not run with loss or delay.
10. **Your own body is shown at the last state of the server, and your head is predicted**, so the body may trail the head by a little.
    Interpolation is global. We have not seen it with a person playing.
11. **Food had to be limited** (the game, not the repository): left alone, the food of the dead piles up without end, and in a small
    crowded world the server ran out of ids to send. There is a limit now, and the oldest pieces go when there are more.
12. **A snake that is born can be run into at once.** There is no time of protection (also the game).
13. **The client sends one input for each frame that is due, so a client below 30 frames a second sends fewer inputs than the server has
    ticks.** The prediction counts a step for each input, so it falls behind and is corrected more. We have not measured it.

## What it costs

`snake_measure` plays the game with bots that read the world, over a simulated network with no loss, and says how long a tick
takes and how much is sent. The numbers are bytes of message sent to each player per second, and how long `ServerHost::Step` takes, from
900 ticks after 90 of warmup, on one Windows machine (MSVC, Release) that was also doing other work. The bytes are the same on every
run; the times change by 10 percent or more.

| Players, starting score | Command | Sent to each player | `Step`, 99th percentile | Heads, segments, food at the end |
|---|---|---|---|---|
| 32, 60 | `snake_measure --players=32 --ticks=900 --warmup=90 --score=60` | 29.2 kbps | 1.7 ms | 31, 732, 4,012 |
| 128, 60 | `snake_measure --players=128 --ticks=900 --warmup=90 --score=60` | 65.1 kbps | 14.7 ms | 116, 2,738, 5,474 |
| 128, 150 | `snake_measure --players=128 --ticks=900 --warmup=90 --score=150` | 147.8 kbps | 30.6 ms | 107, 6,548, 7,997 |

A tick is 33.3 ms at 30 ticks a second, so the last row leaves little room. In a world 80 m across with 128 players
(`--half-size=40 --score=30`), crowded on purpose, the slowest ticks take longer than their time; the game would have to make the
world larger or the crowd smaller, and nothing in this repository changes that.
