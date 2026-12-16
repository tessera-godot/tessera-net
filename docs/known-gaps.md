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
14. **A snake that has grown sees further only if the game gives it more observers.** The range of what a player sees belongs to the
    type of the entity, not to the observer, so a bigger window cannot be asked of one observer. The example gives a snake of full
    size up to four observers around its head, and the engine sends what any of them sees. It works (the tests check that
    everything in the window is within reach of one of them), and it costs more on the server and on the wire: see the table
    below. A range for each observer would be one number instead of four places.
15. **A segment knows its owner and nothing else, so its size comes from the owner.** The client works the radius of a segment out from
    the score on the blip of its owner, which every client has, with the same function as the server (see 7: it cannot ask the type
    of an entity either). A property for the radius on each segment would have been simpler for the client; we tried one on a
    copy of the example, and kept the derived size, which sends nothing more.
16. **The food of a dead snake says whose it was with a number.** There is no kind of property that refers to another entity or to a
    player, so the piece has an integer of 17 bits, the number of the snake plus one, and 0 means nobody. It is sent when the piece
    is made and again when the mark goes away.
17. **The server says which input it used only inside a state buffer.** A client that measures the round trip of its inputs
    (`get_input_round_trip()`) hears nothing if the buffer that said so is lost in a scene that stays still, because a buffer
    with nothing new is not sent again, and the confirmations wait while the byte budget holds entities back. `silent_ms`
    then grows without the connection being lost. The example counts such inputs in `lost` all the same (it is not a count
    of lost packets). A message of its own for the confirmation would fix it, and costs bytes in every tick.
18. **Smoothing hides the error of the prediction, it does not remove it.** After a pause of the network the server has followed
    another path than the client guessed (the inputs that arrived late were used late, or not at all), and the correction that comes
    is as big as the difference. `smoothing_max_seconds` spreads a big correction over more frames, so there is no big step in one,
    and the shown head trails what the server says for that long. Only a rule for the inputs that arrive late, on the server, would
    make the guess better.

## What it costs

`snake_measure` plays the game with bots that read the world, over a simulated network with no loss, and says how long a tick
takes and how much is sent. The numbers are bytes of message sent to each player per second, and how long `ServerHost::Step` takes, from
900 ticks after 90 of warmup, on one Windows machine (MSVC, Release) that was also doing other work: the median of three or more runs. The bytes are the same
on every run of one program; the times change by 10 percent or more. The snakes grow here (the rules as they are in `rules.hpp`), and every
snake sees the same window.

| Players, starting score | Command | Sent to each player | `Step`, 99th percentile | Heads, segments, food at the end |
|---|---|---|---|---|
| 32, 60 | `snake_measure --players=32 --ticks=900 --warmup=90 --score=60` | 42.2 kbps | 1.5 ms | 31, 759, 4,023 |
| 128, 60 | `snake_measure --players=128 --ticks=900 --warmup=90 --score=60` | 94.1 kbps | 13.7 ms | 120, 2,961, 5,430 |
| 128, 150 | `snake_measure --players=128 --ticks=900 --warmup=90 --score=150` | 220.8 kbps | 29.0 ms | 110, 7,497, 7,991 |
| 32, 1024 | `snake_measure --players=32 --ticks=900 --warmup=90 --score=1024` | 234.7 kbps | 8.5 ms | 22, 2,816, 7,994 |

These numbers are higher than the ones this table had before, and most of that is not the growth. The body that follows the path of the
head (so that a snake that coils keeps moving) made every segment move and be sent: the same commands with the program of that time gave
29.2, 65.1 and 147.8 kbps for the first three rows, before the body followed the path, and 44.1, 91.2 and 217.9 kbps after it and before the snakes grew.
The growth itself is between -4 and +3 percent of that (42.2, 94.1 and 220.8 kbps).

A tick is 33.3 ms at 30 ticks a second, so the third row leaves little room. In a world 80 m across with 128 players
(`--half-size=40 --score=30`), crowded on purpose, the snakes grow so wide that almost all of them die, and the game would have to make the
world larger or the crowd smaller; nothing in this repository changes that.

A snake that sees further costs more. The same runs with `--max-view-scale=1.25` or `--max-view-scale=1.5` added to the command (the number is
in `rules.hpp`, 1 means that nobody sees further, and the rules refuse more than 2, which is what the four observers cover):

| Players, starting score | `--max-view-scale` | Sent to each player | `Step`, 99th percentile |
|---|---|---|---|
| 128, 60 | 1.25 | 111.4 kbps | 17.7 ms |
| 128, 60 | 1.5 | 112.9 kbps | 21.9 ms |
| 128, 150 | 1.25 | 242.3 kbps | 42.0 ms |
| 128, 150 | 1.5 | 247.8 kbps | 51.2 ms |
| 32, 1024 | 1.5 | 279.4 kbps | 18.8 ms |

With 128 players of 150 points the tick takes longer than its time, so the game does not widen the view. The cost comes from the
extra observers more than from the size of the window: `--max-view-scale=1.05` and `--max-view-scale=1.1`, which already need
more than one observer, cost almost as much as 1.25 (241 kbps and 37 to 38 ms in that row).
