# Networking reference

This is where the pieces meet. The [relevancy engine](relevancy.md) decides what each player sees, the
[replicated state](replicated-state.md) engine turns it into bytes, and this part moves those bytes between a
server and its players: a transport interface, a simulated network to test against, six messages, a
`ReplicationServer` that runs the whole Network phase of a tick, and a `ClientReplica` that applies what arrives.

New to the terms? Read [Concepts explained simply](../concepts.md) first. This part of the core library is plain
C++20 and does not depend on Godot. Include files are under `tessera/net/`, and the transport ones under
`tessera/net/transport/`.

## The idea in one minute

1. The server and each player talk through a **transport**: something that sends and receives whole messages on
   two channels, one that always delivers in order and one that may lose, repeat or reorder.
2. A player says hello with the version of the protocol and a fingerprint of the replicated schema. The server
   accepts or says why not.
3. Each tick the server first tells each player what became visible or invisible (**event batches**, reliable,
   numbered), then sends what changed (**state buffers**, unreliable).
4. The player applies the events in order and the state buffers whole or not at all, and confirms what it applied
   (**acks**, unreliable). It also sends what the person playing wants to do (**inputs**, unreliable, each one
   repeated in the next messages), and the server hands them to the game.
5. Nothing needs a retry timer. A state buffer that is lost is covered by the next one, because the server keeps
   sending whatever the player has not confirmed.

## The layers

```
 ReplicationServer          ClientReplica
   relevancy + replication     applies events and state
   protocol (6 messages)       protocol
        |                          |
     ITransport  <--- network --->  ITransport
```

The server and the client only know `ITransport`. There are two implementations: `SimulatedNetwork`, which lives in
memory, and an optional transport over real sockets built on ENet (see
[Over real sockets](#over-real-sockets-enet)). Both respect the contract below, and nothing above them changes.

## The transport

```cpp
class ITransport {
public:
    virtual void Poll(std::vector<TransportEvent>& out) = 0;   // append what happened since the last call
    virtual bool Send(TransportConnection, Channel, std::span<const uint8_t>) = 0;
    virtual void Disconnect(TransportConnection) = 0;
    virtual TransportStats Stats() const noexcept = 0;
};
```

A `TransportEvent` is `Connected`, `Disconnected` or `Message` (with its connection, channel and bytes). The
unit is a **message**: whole, with its length, never a piece of one. A transport that has to cut large messages
into packets does it inside and puts them back together.

| Channel | Contract |
|---|---|
| `ReliableOrdered` | Arrives, in the order it was sent, or the connection fails and both sides are told. |
| `Unreliable` | May be lost, repeated or arrive out of order. A message that arrives is whole and has the bytes that were sent. |

Both `Send` and `Disconnect` on a connection that is not open do nothing (`Send` returns false). The server sees
each player as a `TransportConnection` number, starting at 1 and never reused; the player sees the server as
connection 0.

### What the contract does not cover

- **Integrity and authentication.** A message that arrives is assumed to be the one that was sent. A forged but
  well-formed message cannot be told from a real one: a state buffer that claims a tick it does not hold could
  make a player confirm too much. (An ack for a tick the server has not sent is dropped and counted in
  `messages_ignored`, so a player cannot stall its own confirmations.) Checking packets is the job of the
  transport that carries them; the networking libraries commonly used with games do it.
- **Encryption and abuse.** Not handled here.

## The simulated network

`SimulatedNetwork` is a whole network in memory, driven by the tick you give it, so tests and benchmarks run the
real server and the real clients over a bad connection and get the same result every time.

```cpp
NetworkConditions conditions;
conditions.loss = 0.05;            // chance that a packet is lost
conditions.duplicate = 0.01;       // chance that an unreliable message arrives twice
conditions.min_delay_ticks = 1;
conditions.max_delay_ticks = 2;    // each message takes 1 to 2 ticks, chosen at random
conditions.mtu = 1200;             // bytes in a packet
conditions.seed = 7;
SimulatedNetwork network(conditions);

ITransport& server_end = network.Server();
ITransport* client_end = network.AddClient();
network.Advance(tick);             // deliver everything due at this tick
```

What it models:

- **Loss per packet.** A message of `n` bytes needs `ceil(n / mtu)` packets and arrives only if all of them do,
  so a large message is lost far more often than a small one: at 5% loss, a message of three packets is lost
  14% of the time and one of sixty-eight, 97%.
- **Duplicates and delay.** Unreliable messages may arrive twice and out of order, because each takes its own
  random delay.
- **Reliable ordered delivery.** Every reliable message arrives, after the one before it. The simulator does not
  model the delay a retransmission would add.
- **Disconnects.** Either side can close; the other is told, once, after what was already on its way.
- **Repeatable.** The same seed and the same calls give the same bytes in the same order.

What it does not model: bandwidth limits and queues, bursts of loss, jitter that depends on load, packet
headers (the byte counts are the messages', without IP or UDP headers), and the retransmission timing of a real
reliable channel. The loss rule for large messages is an approximation of how a reliable-over-UDP library treats
fragments, so convergence times on a real network may differ.

## The six messages

Every message starts with one byte that says which it is. Whole numbers take 4 bits for each 3 bits of value, so
small ones are cheap. The decoders refuse a message that is truncated, has bytes left over or holds a value that
cannot be right.

| Message | Direction, channel | Carries |
|---|---|---|
| `ClientHello` | player to server, reliable | The protocol version (3 now) and the hash of the schema. |
| `ServerHello` | server to player, reliable | Accepted, or the reason (`VersionMismatch`, `SchemaMismatch`, `ServerFull`); if accepted, the player's connection id, the tick rate, how many compact ids it may use and how many ticks of history it keeps. |
| `EventBatch` | server to player, reliable | A number (1, 2, 3, ...), the tick, and the visibility events of that tick. Sent only when there are events. |
| `StateBuffer` | server to player, unreliable | The tick, how many event batches the server had sent when it wrote it, the newest input sequence of that player that the state reflects (0 if none yet), and the buffer from the replication engine, unchanged. Sent when it holds a record, or when that sequence has moved (see [Prediction and reconciliation](#prediction-and-reconciliation)). |
| `Ack` | player to server, unreliable | The newest tick applied and a mask of the 32 before it. |
| `Input` | player to server, unreliable | Up to 4 inputs, the newest and the 3 before it, each with a sequence number and up to 16 bytes the game defines. See [Player input](#player-input). |

## One tick on the server

`ReplicationServer::Update(tick)` is the whole Network phase. In order:

1. **Read the transport.** New players are greeted (`ClientHello` checked against the version, the schema hash
   and the free slots), players that left are removed, and each ack queues for the replication engine the ticks
   it confirms for the first time. The new inputs of each player go to the game, in order (see
   [Player input](#player-input)). When the reading ends, the queued confirmations are applied together, one player
   per worker, in the order they arrived for each player.
2. **Relevancy.** The relevancy engine updates what each player sees.
3. **Event batches.** For each player with events, one numbered `EventBatch` goes out on the reliable channel,
   and the same events go to the replication engine.
4. **Replication.** The engine writes one buffer per player.
5. **State buffers.** Each buffer that holds a record goes out as a `StateBuffer` on the unreliable channel, with
   the number of event batches sent so far and the newest input the state reflects. A player with nothing to
   receive, or whose budget is empty, gets no message at all, except a player whose newest input has moved since the
   last buffer: it gets a buffer with only the header, which confirms the input and holds no record
   (`ServerStats::input_confirmations_sent` counts these; they are not counted against the budget).
   If the budget left any entity out of a player's buffer, the newest input is not confirmed in it: the buffer repeats
   the number sent before, because the state in it is behind the inputs read (the player's own entity may be one
   of those left out). The number moves on again with the first buffer that leaves nothing out. If that takes longer
   than the client's history of 64 inputs, the prediction pauses and resumes with the next state.
6. **Inputs read.** The inputs this call read are first simulated on the next tick, so the state that went out reflects
   the inputs read by the calls before this one. The server notes, for each player, the newest input read, and the next
   call's buffer carries it.

Before `Update`, call `server.Refresh(table)` for each table, after you have written the replicated columns and
called `table.MarkDirty(entity)`. This is the "quantize what changed" step of [replicated state](replicated-state.md).
It is separate so that you can time it, and so that you can call it once per table.

The server owns the relevancy and replication engines. It overrides `max_connections` and
`max_visible_per_connection` in the configuration you give the relevancy engine, so that both engines and the
protocol agree. Tell the relevancy engine where a player looks from (`server.Relevancy().SetObservers`) when the
player connects; the `on_connected` callback is the place.

| Field of `ServerConfig` | Default | What it does |
|---|---|---|
| `max_connections` | 128 | Players at once. |
| `max_visible_per_connection` | 65,536 | Compact ids per player, 1 to 262,144. |
| `tick_rate` | 30 | Told to the players in the hello, 1 to 1,000. |
| `max_baseline_age_ticks` | 32 | See [replicated state](replicated-state.md#configuration), 1 to 255. |
| `max_unconfirmed_sends` | 8 | The same. |
| `rate_kbps` | 100 | Kilobits per second a player may be sent on average, up to 1,000,000. 0 means no limit. |
| `peak_kbps` | 200 | The most on average over any 10 seconds, from the rate up to 1,000,000. 0 means the rate. |
| `max_buffer_bytes` | 1,100 | The largest state buffer, 64 to 65,535. It fits one packet of the usual 1,200 bytes. |
| `resend_margin_ticks` | 1 | Added to the measured round trip before an unconfirmed entity is sent again, 0 to 30. |
| `min_resend_ticks`, `max_resend_ticks` | 2, 30 | The shortest and the longest wait, 1 to 255. |
| `initial_resend_ticks` | 6 | The wait until the first round trip of a player has been measured. |
| `type_weight[type]` | 1 for every type | How much a type counts when there is not room for everything, 1 to 255. |
| `max_inputs_per_tick` | 8 | Most new inputs handed to the game for one player in one `Update`, 1 to 64. See [Player input](#player-input). |

The pacing and the budget are described in [replicated state](replicated-state.md#pacing-and-the-budget). The server
measures each player's round trip itself: the ticks between writing a buffer and the first ack that confirms it
(only the newest tick of an ack counts, because the older ones were confirmed late by design), and it takes the
event batches it sends out of the player's budget too.

The constructor throws `std::invalid_argument`, naming the field, for a value out of range, and for an entity type
that players can see (a spatial range above zero, always relevant, or owner only) but that has no schema.

A player who breaks the protocol on the reliable channel (a message that cannot be read, or one a player never
sends, an `Input` among them) is disconnected and counted in `Stats().protocol_errors`. The same on the unreliable
channel is only dropped and counted in `malformed_messages`. An ack or an input before the hello is ignored and counted
in `messages_ignored`.

## The player's side

```cpp
ClientReplica client(transport, schema);
client.Poll();                       // once per tick: the only thing that reads the transport
client.State();                      // Connecting, Handshaking, Connected, Rejected or Disconnected
client.WordsOf(entity);              // the newest quantized state of a visible entity, or nullptr
client.ForEachEntity([](EntityId, const uint32_t* words) { /* ... */ });
client.SendInput(bytes);             // one input of the player: its sequence number, or 0 if nothing was sent
client.ConfirmedInputSequence();     // the newest input the server says it used, or 0 (see Player input)
client.SetInterpolation(config);       // show the other entities a little in the past, smoothed (see below)
client.Disconnect();
```

The client connects by itself: it sends its hello when the transport opens the connection, applies what the server
sends and confirms it. It does the following, and you do nothing:

- **Events in order.** Each `EventBatch` must be the next number. The reliable channel never repeats or skips one,
  so a repeat or a gap is a protocol error and ends the connection. Events that name an entity or a compact id that
  cannot exist end it too.
- **State only after the events it depends on.** A `StateBuffer` says how many event batches the server had sent
  when it wrote it. If the client has applied fewer, it keeps the buffer (up to 64) and applies it when the
  batches arrive; the oldest is dropped when too many wait. This is what stops state from being copied onto the
  wrong entity when a state buffer overtakes the events of its tick.
- **Whole or nothing.** A buffer the receiver refuses (late, from before the entity entered, or written against a
  state the client does not have) is counted in `buffers_refused` and not confirmed. The next buffer fills the gap.
- **One ack per `Poll`.** The newest applied tick and a mask of the 32 before it, so a lost ack is covered by the
  next one. The server remembers 64 ticks and confirms each tick once.

`ClientReplica::Stats()` counts buffers applied, refused, held and dropped, protocol errors, acks sent, malformed
and ignored messages, and the inputs sent and refused.

## Player input

A client sends what its player wants to do with `SendInput(bytes)`. The core does not know what the bytes mean: the
game defines them, at most 16 of them (`kMaxInputBytes`; an empty input is fine).

```cpp
const uint8_t keys[] = {127, 0};     // for example: full push along x, none along z
const uint32_t sequence = client.SendInput(keys);
```

- **The answer** is the input's sequence number: 1 for the first, then 2, 3, ... (after 4,294,967,295 it starts again
  at 1). It is 0, and nothing is sent, when the client is not `Connected` (before the connection is accepted, after
  it ended, or after a refusal) and when the input is larger than 16 bytes; the second case is counted in
  `Stats().inputs_refused`. It is safe to call in any state. A client that predicts also applies its rule to the input
  here (see [Prediction and reconciliation](#prediction-and-reconciliation)).
- **Each input travels in four messages.** A message on the unreliable channel carries the new input and the up to 3 before
  it, so a lost message is usually covered by the next one. Nothing tells the client, by itself, whether the server got
  an input: the state buffers say which input they reflect (see
  [Prediction and reconciliation](#prediction-and-reconciliation)). The worst message, 4 inputs of 16 bytes, is at most 80
  bytes. A burst of more than 3 lost messages loses the inputs that only those carried.
- **The server** judges each input against what it already delivered for that player. A repeat is dropped
  (`inputs_repeated`), an input older than the newest delivered that never arrived is dropped (`inputs_old`), and a new one is
  handed to the game, in the order it was sent. The sequence numbers are compared as serial numbers, so they can wrap
  around 2^32. This state belongs to the connection: a player that takes the place of one that left starts from zero.
- **A limit.** `ServerConfig::max_inputs_per_tick` is the most new inputs handed to the game for one player in
  one `Update`. The rest are dropped and counted in `inputs_dropped` without moving the window, so the next message
  that repeats them delivers them, still in order, as long as they are within the 3 inputs a message repeats; older
  ones are lost. Every message is still decoded, so the limit only caps what reaches the game, not the work of reading
  the messages. `inputs_dropped` counts drop events: an input dropped again when a later message repeats it counts
  again.
- **The game** gets each input from `ReplicationServer::SetInputHandler`, which `ServerHost` connects to
  `IGameLogic::OnPlayerInput(player, sequence, bytes)`. It is called while the transport is read, never after the
  player's disconnect callback, and the bytes are only valid during the call. They come from a client: check their size
  and their range before using them. Without a handler the server still judges and counts them (`inputs_delivered`).
- `ServerStats` has `inputs_delivered`, `inputs_repeated`, `inputs_old` and `inputs_dropped`. The reasons for these
  choices are in [record 0017](../adr/0017-player-input.md).

**Which input the server used.** Every state buffer carries the sequence number of the newest input the server had
used for that player when it wrote the buffer, so there is no extra message for it. `ClientReplica::ConfirmedInputSequence()`
gives the newest of those numbers that a buffer the client applied has said. It is 0 before the first one and again after
a new connection or a drop. It only moves forward: a buffer that arrives late, with an older number, does not take it
back, and the numbers are compared as serial numbers, so it goes on correctly when they wrap around 2^32. It does not
need prediction to be on.

### Round trip of the inputs

`InputRoundTrip` turns that into a measure of how long an input takes to be seen as used. It reads no clock: you give it
the time of each event in whole milliseconds, from any clock that only goes forward, so the resolution is 1 ms.

```cpp
InputRoundTrip round_trip;
const uint32_t sequence = client.SendInput(bytes);
round_trip.Sent(sequence, now_ms);                                        // when the player acted
client.Poll();
round_trip.Confirmed(client.ConfirmedInputSequence(), now_ms);            // after each Poll
const InputRoundTripStats stats = round_trip.Stats(now_ms);
```

- `Sent` ignores the sequence 0 and one it has already got. Up to 256 inputs wait for their confirmation; the oldest is
  dropped when more do.
- `Confirmed` returns true when the number is news, that is, newer than the last one confirmed. It then measures the
  input of that number (if it still waits) and forgets the older ones that wait without a measure: the server used
  them, but only the newest was seen. It returns false, and changes nothing, for 0 and for an old number.
- `Stats` gives `samples`, `mean_ms`, `worst_ms` and `last_ms` over the newest 120 round trips, with -1.0 while there are
  none, and `silent_ms`: 0 when no input waits for a confirmation, otherwise the time since the later of the last news
  and the sending of the oldest input that waits. A player who sends nothing has no input that waits, so their `silent_ms` is 0. The silence counts from the
  first input that was never confirmed even after more than 256 of them went out. It is not proof of a lost connection:
  a state buffer is not sent when nothing changed for the player, so a confirmation lost in a scene that stays still is not
  sent again, and confirmations wait while the byte budget holds entities back.
- It measures the latency of an input until the state that reflects it, which is what a game cares about, and not the
  time of a ping. It has a floor of one to two ticks of the server (33 to 66 ms at 30 ticks a second): the server uses an
  input in its next tick and the confirmation comes in the buffer after it. Nothing here allocates.
- `ClientSession` of the Godot extension does this for you, with the clock of Godot (see
  [the guide](../guides/using-the-client-in-godot.md#know-how-the-network-is-doing)).

## Prediction and reconciliation

The client can move the player's own entity at once, before the server has answered, with a movement rule the game
writes for the client (the server has its own copy), and correct it when the state of the server arrives. The
reasons for the choices are in [record 0018](../adr/0018-prediction-and-reconciliation.md).

```cpp
tessera::net::PredictionConfig config;
config.entity = own_entity;                 // the entity of the player
config.properties = {0};                    // by index in the type's schema: here its position
config.rule = [](std::span<double> state, std::span<const uint8_t> input, double dt) {
    // state[0], state[1], state[2] are x, y, z; change them to what one step of dt seconds with this input gives
    state[0] += static_cast<int8_t>(input[0]) / 127.0 * 8.0 * dt;
    return true;                            // false if the rule could not be applied
};
client.SetPrediction(config);               // false, with the reason, if it cannot work
// every tick: client.SendInput(...); client.Poll(); client.AdvancePrediction(seconds_since_last_frame);
double shown[3];
if (client.Predicted(shown)) { /* draw the player at shown */ }
```

- **What is predicted.** One entity, the player's, and the properties the game names: a position is 3 numbers, an angle
  1 (radians), an integer 1 and an enum 1. A bit mask cannot be predicted. `SetPrediction` refuses a configuration that
  cannot work and says why; it is safe to call in any state, and the prediction starts when the next state buffer is
  applied.
- **The step.** Each `SendInput` applies the rule once, with `dt` equal to one over the tick rate of the server's hello.
  **The game has to send one input for every tick of the server, zeros included.** A client that stops sending leaves
  the server holding the last axes (the example server for up to half a second), and the two drift apart.
- **Reconciliation.** When a state buffer newer than the last one used is applied, the client drops the inputs the
  buffer says the server has used, starts from the server's state of the entity and applies the rule to the inputs that
  are left. An older buffer is ignored for the prediction. If the entity leaves the view, or the connection ends, the
  prediction is dropped (the configuration stays), and it starts again with the next state.
- **The error.** The distance, over the position properties, between what was shown and the corrected state, in
  `PredictionInfo().last_error`; an angle has its own number, `last_angle_error`, in radians (0 to pi, the shorter way
  round the circle, the biggest of the predicted angles). A difference slides away, moved by
  `AdvancePrediction(seconds)`: a position in a straight line, an angle the shorter way round, in the same time. An
  integer or an enum has nothing between its values and changes at once. The time depends on the error of the position:
  `smoothing_seconds` (0.1 by default, 0 to 5) for an error of 0, up to `smoothing_max_seconds` for an error of
  `snap_distance` (2 world units by default), in proportion. The default of `smoothing_max_seconds` is 0, which means the
  same as `smoothing_seconds`: every correction takes that long. A value that is not 0 cannot be below
  `smoothing_seconds` (and 5 is the most), so to raise both, set the longest one first. An error of the angle alone takes
  `smoothing_seconds`, and never makes the shown state jump. Above `snap_distance` the shown position **and angle**
  jump. The shown angle is not wrapped into a range (it can read -0.08 or 6.35): compare it with `wrapf` or
  `angle_difference`, while the interpolated angle is always from 0 to 2 pi. Because it slides over the correction
  time, a head can turn slightly behind the real state. To lower both times, set the shorter one first; the part of a
  slide that is left stays the same when the times change. The core reads no clock.
- **The history** holds 64 inputs (`Predictor::kHistoryCapacity`). If the server confirms none of them for that long, the
  prediction pauses (`Prediction() == Paused`, `history_overflows` counts it) and starts again with the next state.
- **A rule that fails** (it returns false, throws, or leaves a number that is not finite) ends the prediction
  (`Prediction() == Failed`, `rule_failures`) until `SetPrediction` is called again. The exception does not leave the
  client.
- **A rule must not call back into the client.** It runs inside `SendInput` and `Poll`. While it runs, `SendInput`
  returns 0, `Poll` and `Disconnect` do nothing, and `SetPrediction` (and the settings) are refused; `ClearPrediction`
  and `Advance` do nothing. `RuleRunning()` says whether a rule is running. Reading values is fine.
- **How much error to expect.** With a rule equal to the server's and one input for every tick, a correction is within
  the quantization step of the schema on a steady network. With delays between 0 and 2 ticks it reached 0.27 m at worst.
  On a very bad network (30% loss, 10% duplication and delays between 0 and 2 ticks) the corrected error reached about
  0.6 m at the 95th percentile and 1.1 m at worst, covered by the slide. It comes from the server applying one step for
  each tick with the axes of the last input it has. The way to remove it is for the game to tell the core which input it
  applied, and that is not built yet.
- **The other entities** are not predicted. They can be shown smoothed, a few ticks in the past (see the next section), which
  leaves them a little behind the entity that is predicted.
- `ClientReplica` has `SetPrediction`, `SetPredictionSettings` (with two or three numbers: the one with three also sets
  the longest smoothing time, and the one with two keeps it), `ClearPrediction`, `AdvancePrediction`, `Prediction`,
  `PredictionInfo` (reconciliations, snaps, rule failures, history overflows, last error, last angle error),
  `PredictionPending`, `PredictedComponents`, `Predicted` and `TickRate`.

A server hello that cannot work (a protocol version that is not the client's, more than 262,144 compact ids,
a baseline age outside 1 to 255 ticks or a tick rate outside 1 to 1,000) is a protocol error and ends the
connection. When the server says no, the client ends in `Rejected`, with the reason in `Rejection()`.

## Interpolation of the other entities

The client can show the entities it does not control a little in the past, moving each one along the line between the
two states it received on either side of that moment. The reasons for the choices are in
[record 0019](../adr/0019-interpolation-of-the-other-entities.md). Nothing in the protocol changed.

```cpp
tessera::net::InterpolationConfig config;   // the defaults: 2 ticks, 2.5 world units, 8 ticks
config.delay_ticks = 2;                     // how far behind the newest state (0 to 30)
config.max_delay_ticks = 8;                 // 0 keeps the delay fixed; above it, the delay follows the network
client.SetInterpolation(config);            // false, with the reason, for a value out of range
// every frame: client.Poll(); client.AdvanceInterpolation(seconds_since_last_frame);
double shown[3];
if (client.DisplayedValue(entity, /*property index*/ 0, shown)) { /* draw the entity at shown */ }
const uint32_t* words = client.DisplayedWords(entity);   // the state in force at the time shown
```

- **What it does.** The time shown is a number of ticks, aimed at the newest tick applied minus `delay_ticks`. A
  position is blended linearly in `double`, on the values the words stand for; an angle goes the short way round
  (`DisplayedValue` gives 3 numbers for a position, 1 for an angle and `false` for any other kind of property); an
  integer, an enum and a set of flags change all at once, at the tick of the state that brings them (read them from
  `DisplayedWords`). Nothing is extrapolated: after the newest state an entity stays where it is.
- **How it is fed.** `ReceiverState::Apply` tells an `IRecordObserver` about each record it stores, late states
  included, and `ClientReplica` passes the interpolator as the observer only while interpolation is on. The clock starts
  with the first state buffer applied and sees every buffer applied whole, one that has no record of the entity included.
  Entities that become visible, leave or change compact id are told to the interpolator in the same call that tells the
  receiver. `SetInterpolation` works in any state; connected, it starts from the newest state of each visible entity. The
  configuration stays through a disconnect and a reconnection, the states do not.
- **The history.** Each visible entity keeps its newest `max(delay_ticks, max_delay_ticks) + 6` states in order of tick, in a pool for each type
  that is taken when the entity becomes visible, so nothing is allocated when a state arrives or a value is read. A state
  out of order is put in place, a repeat is ignored (`states_ignored`), and when the history is full the oldest leaves.
- **The clock.** `AdvanceInterpolation(seconds)` moves the time shown by `seconds` times the tick rate. Within 2 ticks of its
  aim it runs at the speed of time, a tenth slower further ahead and a tenth faster further behind; more than 4 ticks
  behind, it jumps to the aim (`resyncs`); it never passes the newest tick (`stalls` counts the times it had to wait).
  Negative or not finite time does nothing. The core reads no clock.
- **A delay that follows the network.** With `max_delay_ticks` at 0, the default, the delay is `delay_ticks` and stays
  there. With a larger one (up to 30, and not below `delay_ticks`), `delay_ticks` becomes the shortest delay and the
  interpolator picks one between the two from how late the state buffers arrive. Every buffer says how late it came: the
  time of its arrival, counted in ticks by the time `AdvanceInterpolation` adds up, minus its tick, less the smallest such
  number of the last 10 seconds, which is what the way takes with nothing in the queue. That is the lateness
  (`InterpolationInfo().lateness_ms`). The delay is the worst lateness of the last second plus 20 ms, rounded up to whole
  ticks and kept between the two limits. It goes up at once; it stays for 2 seconds before it may come down, and then comes
  down one tick a second, never below what the last second asks for. A buffer that arrives late and out of order counts
  as well, though it does not move the clock. The tick rate comes from the hello of the server, and `ClientReplica` passes
  it on (an `Interpolator` used alone needs `SetTickRate`); without it nothing is measured and the delay stays at
  `delay_ticks`. The time shown never goes back: when the delay goes up, it runs a tenth slower until it is inside its
  band again. The price is showing the other entities up to `max_delay_ticks` ticks in the past while the network is bad.
  A `max_delay_ticks` equal to `delay_ticks` only measures. A new connection starts again from the shortest delay. The
  20 ms, the 10 seconds, the second, the 2 seconds and the tick a second are fixed in `Interpolator`.
  Three things to know. First, `delay_ticks` is the shortest delay only up to 50 ticks a second: once it measures, the
  delay is never below the margin in ticks, `ceil(0.02 x tick rate)` (1 up to 50 a second, 2 from 51 to 100, 3 from 101 to 150), so the
  shortest is the larger of the two. Second, the measuring takes the tick rate the server announced as the truth: a
  server that runs below it (overloaded) sends its buffers further apart than a tick, which looks like a network that
  is getting late, and the delay stays higher for as long as the overload lasts. Third, the time that `AdvanceInterpolation`
  adds up is the time the caller passes: a long stall of the client (the extension gives at most a quarter of a second
  to each `poll()`, so a stall of more than that) makes the buffers that follow look late by the rest, and the delay
  is raised for the 10 seconds that the fastest arrival is remembered, and then comes down a tick a second.
- **A long gap or a jump is held.** Two neighbouring states more than `max_gap_ticks` (8) ticks apart (`gap_holds`), or
  more than `snap_distance` (2.5 world units, all the positions of the type added) apart (`snaps`), are not blended: the
  entity stays at the older one and goes to the newer when the time shown reaches the newer. Keep `snap_distance` above
  the speed of your fastest entity times `max_gap_ticks` over the tick rate.
- **The entity that is predicted** is not interpolated by the extension: it asks the prediction (see the guide).
- **What it costs.** With 10,000 visible entities of 5 words and a delay of 2 ticks, in a build with optimization:
  taking in a tick of states 0.27 to 0.29 ms, reading every position 0.11 to 0.12 ms, advancing the clock a few
  nanoseconds, and 256 bytes of memory for each entity (`InterpolationMemoryBytes()`), against about 5.9 KB that the
  receiver already keeps for an entity that changes every tick. It costs nothing while it is off. A delay that follows
  the network also keeps two small windows for each connection, of `ceil(10 x tick rate) + 64` and `ceil(tick rate) + 64`
  entries of two `double`s each (7,328 bytes at 30 ticks a second); nothing is allocated while it works. See
  [benchmarks](../benchmarks.md).
- `ClientReplica` has `SetInterpolation`, `ClearInterpolation`, `AdvanceInterpolation`, `InterpolationSet`,
  `Interpolating`, `InterpolationSettings`, `InterpolationInfo` (states, states ignored, gap holds, snaps, stalls,
  resyncs, the delay in force, the lateness and the times the delay changed), `DisplayedTick`, `InterpolationLag`, `InterpolationMemoryBytes`, `InterpolationEntities`,
  `InterpolationStateCount`, `InterpolationStateTick`, `DisplayedWords`, `DisplayedValue` and `StateTickOf`.

## What it costs

Measured numbers, with the machine and the code that produced them, are on the
[benchmarks page](../benchmarks.md#7-the-whole-network-path). In a world of 200,000 entities with 128 players who
each see about 1,750 of them, over a network that loses 5% of what it carries and delays every message by one to
two ticks, with a sixth of the entities changing in every tick:

- **A tick of the Network phase takes about 32 ms on one thread and about 9 ms with eight workers.** The goals
  are 3.3 ms and 1 ms. **Neither is met.** Writing records is a small part of it. On one thread the biggest part
  is now deciding what goes into each player's buffer (about 16 ms) and then relevancy (about 13 ms); with eight
  workers both shrink, and what is left that runs on one thread is mostly folding the changes of the grid and
  filing them by cell before relevancy can share the work (about 3 of the 9 ms). This
  scenario moves 33,000 of 200,000 entities in every tick, about 48 times as many as the relevancy benchmark
  moves (700). The breakdown is in [section 7 of the benchmarks](../benchmarks.md#7-the-whole-network-path). With fewer
  entities moving the phase is much closer: about 3.5 ms on one thread and 1.2 ms with eight workers at 1,000 moving
  entities per tick. How the time grows with the load is in
  [the curve](../benchmarks.md#the-time-of-the-phase-by-entities-moving), and the goals by load are in
  [record 0012](../adr/0012-network-phase-as-a-curve.md).
- **The server sends each player 98 kbps on average and 173 kbps at the busiest 10 seconds.** The goals are 100 and
  200, and they hold: a player who has been connected a while cannot be sent more than the budget. A new player
  gets a quick start from the saved-up budget, so the first seconds are above the average.
- **The price is how current the player's copy is.** With a sixth of the world changing in every tick, the changes
  are worth about 280 kbps per player and the budget carries 100, so each entity reaches the player about a third
  as often as it changes. At any moment 70% of the entities a player sees are not in the state the server holds
  (31% without a budget, where only the network's delay and the waits make a copy old). When the world stops, a
  player catches up in about two seconds (68 ticks).
- **Sending again is paced.** The server writes about 1.1 records for each change instead of 3.3, because it waits
  for the confirmation of an entity (the player's measured round trip plus a tick) before sending it again.
- Everything converges. Every player ends up with exactly what the server has once the world stops changing.
  A player who joins a running world gets everything it sees in about 61 ticks. Server and clients run the same
  with one worker or eight.
- A player costs about 1.8 MB in memory on the server and its own client together.

What lowers the time is next: making relevancy and replication faster. What would make the budget feel better is
sending what is near the player more often than what is far, which is not built yet.

## Over real sockets (ENet)

`EnetServerTransport` and `EnetClientTransport` are implementations of `ITransport` over UDP, built on
[ENet](https://github.com/lsalzman/enet). They exist only when you ask for them, because ENet is downloaded on the
first configure:

```powershell
cmake --preset windows-msvc-enet        # or any configure with -DTESSERA_BUILD_ENET=ON
cmake --build --preset windows-msvc-enet-release
```

Then link `tessera_net_enet` to your target and include `tessera/net/transport/enet_transport.hpp`. With the
option off nothing is downloaded and nothing about the default build changes. The reasons for the choices below are
in [record 0013](../adr/0013-enet-as-the-first-real-transport.md).

- **Channels.** A reliable message is a reliable packet on ENet channel 0; an unreliable message is an unreliable
  packet on channel 1, split into fragments if it is larger than a datagram. If one fragment is lost the whole message
  is lost, and nothing is sent again (the one exception, in ENet 1.3.18, is that one unreliable packet in every 65,536 on a
  channel is sent as a reliable one, at the rollover of its sequence number).
- **Connections.** The server listens on `EnetServerConfig::port` (0 lets the system choose, and `Port()` says which);
  the constructor throws `std::runtime_error` with the cause if the socket cannot be opened. The client's
  constructor asks for the connection, and `Connected` arrives from `Poll` when ENet confirms it; `timeout_ms` is how
  long it waits without an answer, also while connecting. Ids are as in the contract above: the server sees 1, 2, 3 and
  never reuses one, and a client sees the server as 0. `Disconnect` lets the messages sent before it go out first. A peer that goes silent is detected with ENet's default
  timeouts (a limit of 32, a minimum of 5,000 ms and a maximum of 30,000 ms in 1.3.18; the server's are not tuned, the
  client's follow `timeout_ms`). `Poll`, `Send` and `Flush` must be called from one thread.
- **A connection that goes silent.** A client that leaves with notice (`Disconnect`, or its transport destroyed) is
  released by the server at its next tick. One that stops answering is released when ENet gives up on it. With the example
  server over loopback on one machine, a client that stopped being served was released after about 6 seconds (between 6.0
  and 6.8 seconds in the runs on Windows, and 6.2 seconds every time on Linux with gcc and with clang, in a container),
  which is inside ENet's limits of 5 and 30 seconds. The server drops the entity of
  that player in the same tick in which it releases the connection, so a client that connects in between has an entity of
  its own for that time while the old one is still seen by the others, and it never takes the old one over.
- **`Flush()`.** `Send` queues, and the datagrams leave on `Flush()` or on the next `Poll`. Call it on the server
  after `Update`, and on the client after `Poll` (the client's confirmation is sent inside `Poll`).
- **Statistics.** `Stats()` counts the message bytes that `Send` accepted and `Poll` handed over. ENet does not say
  which message a lost packet carried, so `messages_lost` is always 0 here. `Wire()` has the bytes that went through
  the sockets, ENet's own headers included.
- **Left out.** Encryption, authentication, reconnecting into an old session (a client that comes back is a new connection), and any tuning of ENet. It has been
  built, tested and measured on Windows, and only on localhost; see "Running a server" for Linux.

A server, one entity and one player over a UDP port on this machine; the rest is the example at the end of this
page.

```cpp
#include <chrono>
#include <cstdint>
#include <thread>

#include "tessera/net/client_replica.hpp"
#include "tessera/net/entity_table.hpp"
#include "tessera/net/job_system.hpp"
#include "tessera/net/replication_server.hpp"
#include "tessera/net/spatial_grid.hpp"
#include "tessera/net/transport/enet_transport.hpp"

using namespace tessera::net;

// 1. The same world, schema and server as in the simulated example; only the transport changes.
struct MobColumns {
    float x[kPageSlots];
    float y[kPageSlots];
    float z[kPageSlots];
};
ReplicationSchema schema;
schema.AddType(1,
               {PropertyDescriptor::Position(TESSERA_COLUMN(MobColumns, x), TESSERA_COLUMN(MobColumns, y),
                                             TESSERA_COLUMN(MobColumns, z), 0.01f, 5000.0f)});
EntityTable<MobColumns> table(TableConfig{0, 1});
SpatialGrid grid(GridConfig{64.0f, 64.0f, 64.0f});
RelevancyConfig relevancy;
relevancy.types[1] = TypeRelevancy{RelevancyMode::AlwaysRelevant, 0.0f, 0.0f};

// 2. The server listens on a UDP port (0 lets the system choose; `Port()` says which).
EnetServerConfig listen;
listen.bind_address = "127.0.0.1";
listen.port = 0;
EnetServerTransport transport(listen);

ThreadPoolJobSystem jobs(1);
RelevancyGroups groups;
ServerConfig config;
config.max_connections = 8;
config.max_visible_per_connection = 1024;
ReplicationServer server(config, relevancy, schema, grid, groups, jobs, transport);

// 3. One entity that every player sees.
const EntityId mob = table.Create();
const auto where = table.Find(mob);
MobColumns& columns = table.Columns(where->page);
columns.x[where->slot] = 120.5f;
columns.y[where->slot] = 0.0f;
columns.z[where->slot] = -40.25f;
table.MarkDirty(mob);
grid.Insert(mob, 120.5f, 0.0f, -40.25f);
server.Relevancy().OnEntityCreated(mob);

// 4. A player connects to that port and says hello by itself.
EnetClientConfig dial;
dial.server_address = "127.0.0.1";
dial.server_port = transport.Port();
EnetClientTransport client_transport(dial);
ClientReplica client(client_transport, schema);

// 5. Every tick: the client reads, the server runs its network phase, and both hand the datagrams to
//    the socket. Call `Flush` after `Poll` (the confirmation) and after `Update` (the state).
for (uint64_t tick = 0; tick < 100 && client.WordsOf(mob) == nullptr; ++tick) {
    client.Poll();
    client_transport.Flush();
    server.Refresh(table);
    server.Update(tick);
    transport.Flush();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
}

const uint32_t* quantized = client.WordsOf(mob);
TESSERA_CHECK(client.State() == ClientState::Connected);
TESSERA_CHECK(client.VisibleCount() == 1);
TESSERA_CHECK(quantized != nullptr &&
              quantized[0] == 512'050); // x = 120.5 m is 512,050 steps from -5,000 m
```

## Running a server

The server library, `tessera_server` (in `server/`), is everything a server needs around the code of your game: it reads
the settings, builds the world your game describes, runs the tick loop at a fixed rate, stops cleanly and writes a log.
It links only the core, and it is not built unless you ask for it:

```powershell
cmake --preset windows-msvc-server      # or any configure with -DTESSERA_BUILD_SERVER=ON
cmake --build --preset windows-msvc-server-release
```

The example program, `tessera_example_server`, also needs ENet (`-DTESSERA_BUILD_ENET=ON`, or the `windows-msvc-enet`
preset). The reasons for the design are in [record 0014](../adr/0014-the-server-as-a-library-plus-an-example.md).

**What your game implements.** `IGameLogic` has seven members. It is the first version of the interface, so it may
change.

| Member | When it is called |
|---|---|
| `DescribeWorld()` | Once, from the host's constructor. Returns a `WorldSetup`: the schema, the relevancy settings, the grid cell size and the replication settings the game wants (the host sets the player limit and the tick rate itself). |
| `OnStart(context)` | Once, before the first tick. Make your tables and your first entities. The context has the shard id, the tick rate, the replication server, the grid, the groups, the jobs, the logger and a `request_stop` function. |
| `OnTick(dt_seconds)` | Once per tick, which is every `1 / tick_rate` seconds when the server keeps up. After a tick that took longer than that, the next one starts at once and the schedule starts over; there is no catch-up, so the gap can be longer. `dt_seconds` is always the nominal `1 / tick_rate`. Simulate, then call `context.replication.Refresh(table)` for each table. |
| `OnPlayerConnected(player)`, `OnPlayerDisconnected(player)` | While the network phase reads the transport. A player who leaves before saying hello gets neither call. |
| `OnPlayerInput(player, sequence, bytes)` | While the network phase reads the transport, once for each new input of a player, in the order the player sent them, and never after `OnPlayerDisconnected` for that player. The bytes come from the client: check them. The default does nothing. |
| `OnShutdown()` | Once, after the last tick and after what was pending has been handed to the transport. |

None of them may throw. If `OnTick` throws, the host logs it, still calls `OnShutdown`, and `Run` returns 1. The same
goes for `OnStart` (the host never ticks after that), for the final flush and for `OnShutdown`.

**One tick.** The host calls `OnTick`, then runs the network phase (`ReplicationServer::Update`), then calls the
function you gave it to flush the transport (`EnetServerTransport::Flush`, for ENet). `ServerHost::Step()` runs one tick
without waiting, which is what tests use; `Run()` runs ticks at the configured rate until a stop is requested.

**The shard id.** `shard_id` is a setting (0 to 4,095). The host gives it to your game in the context, and you put it
in `TableConfig{shard, type}`, which is how it reaches the 12 bits of the entity id. It is the only thing the server
does for a world split across several servers; moving entities between them is not built.

**Stopping.** `ServerHost::RequestStop()` sets a flag. It is safe to call from another thread, from a signal handler and
from inside a callback, and calling it again changes nothing. The host finishes the tick in progress, flushes the
transport, calls `OnShutdown` once and `Run` returns 0. A request made before `Run` starts means no tick at all. The
example program turns Ctrl+C and the termination request of the system into a call to it (Ctrl+C, Ctrl+Break and closing
the console on Windows, SIGINT and SIGTERM on Linux). After the stop nobody reads the transport, so no new player is
accepted; the owner of the transport closes it.

**The log.** Lines go to a sink you choose (`StdoutSink()` writes to the standard output) and look like
`2026-11-11T18:47:03.042Z INFO  listening on port 7777`: the time in UTC, the level and the message. With
`summary_interval` set, the host also writes a line every that many seconds with the tick, the number of players and
the bytes sent and received per second. Those counts come from `ITransport::Stats()`: they are the bytes of the
messages, not the bytes ENet puts on the wire (`Wire()` has those).

Right after each summary line comes a line about how the ticks ran in the same window, for example
`pace tps=29.97 worst_gap_ms=41.3 late=2`: the ticks per second, the longest time between the start of two ticks, and
how many of those gaps were longer than one and a half ticks (`late`, a tick that came late). The instant of a
tick is taken at the end of its network phase, so a pause of the whole process shows up in the gap, and a game that
takes long to simulate does too, as a longer gap; the time of the simulation by itself is not in the line. A gap
between the last tick of one window and the first of the next counts in the next window, so a stall at the turn of a
window is not lost. `pace` has no setting of its own: it goes with `summary_interval`, and there is none when that is 0.
When a game looks like it has a bad connection, `late` above 0 while the ping goes up means the server paused, not the
network.

**The settings.** `ResolveConfig` reads them from a file of `key=value` lines (`--config=<path>`; `#` starts a comment)
and from `--key=value` arguments, which win over the file. A key that is unknown or given twice in one source, a value
that is not a plain number and a value out of range are errors that name the key, and the server does not start.

| Key | Meaning | Range | Default |
|---|---|---|---|
| `port` | UDP port to listen on | 1 to 65,535 | 7777 |
| `max_players` | Players at once | 1 to 65,535 | 128 |
| `tick_rate` | Ticks per second | 1 to 1,000 | 30 |
| `threads` | Threads for parallel work, the main one included | 1 to 256 | 1 |
| `shard_id` | Number written into every entity id | 0 to 4,095 | 0 |
| `log_level` | `debug`, `info`, `warn` or `error` | | `info` |
| `summary_interval` | Seconds between summary lines; 0 turns them off | 0 to 3,600 | 0 |

The smallest game that runs on a server, over a network in memory. The same code runs over ENet when the host is given
an `EnetServerTransport` (see `server/example/main.cpp`). It is compiled and run as a test.

```cpp
#include "tessera/net/client_replica.hpp"
#include "tessera/net/entity_table.hpp"
#include "tessera/net/transport/simulated_network.hpp"
#include "tessera/server/game_logic.hpp"
#include "tessera/server/server_host.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <memory>
#include <string>

using namespace tessera::net;
namespace server = tessera::server;

// 1. The game: one kind of entity with a position, and one entity that stays where it is.
struct MobColumns {
    float x[kPageSlots];
    float y[kPageSlots];
    float z[kPageSlots];
};

class MiniGame final : public server::IGameLogic {
public:
    MiniGame() {
        schema_.AddType(
            1, {PropertyDescriptor::Position(TESSERA_COLUMN(MobColumns, x), TESSERA_COLUMN(MobColumns, y),
                                             TESSERA_COLUMN(MobColumns, z), 0.01f, 5000.0f)});
    }

    // What the host needs before it can build anything: the schema, and who sees what.
    server::WorldSetup DescribeWorld() override {
        server::WorldSetup setup;
        setup.schema = &schema_;
        setup.relevancy.types[1] = TypeRelevancy{RelevancyMode::AlwaysRelevant, 0.0f, 0.0f};
        return setup;
    }

    // Once, before the first tick: make the table, with the shard id of the server in its ids, and
    // one entity.
    void OnStart(server::ServerContext& context) override {
        context_ = &context;
        table_ = std::make_unique<EntityTable<MobColumns>>(TableConfig{context.shard_id, 1});
        mob = table_->Create();
        const auto where = table_->Find(mob);
        MobColumns& columns = table_->Columns(where->page);
        columns.x[where->slot] = 120.5f;
        columns.y[where->slot] = 0.0f;
        columns.z[where->slot] = -40.25f;
        table_->MarkDirty(mob);
        context.grid.Insert(mob, 120.5f, 0.0f, -40.25f);
        context.replication.Relevancy().OnEntityCreated(mob);
    }

    // Every tick: simulate, then hand the changes of each table to the replication layer.
    void OnTick(double /*dt_seconds*/) override {
        context_->replication.Refresh(*table_);
    }

    void OnPlayerConnected(ConnectionId player) override {
        context_->log.Info("player " + std::to_string(player) + " is in");
    }

    void OnShutdown() override {
        stopped = true;
    }

    const ReplicationSchema& Schema() const {
        return schema_;
    }

    EntityId mob = EntityId::Null();
    bool stopped = false;

private:
    ReplicationSchema schema_;
    server::ServerContext* context_ = nullptr;
    std::unique_ptr<EntityTable<MobColumns>> table_;
};

TESSERA_TEST(server_reference_example) {
    MiniGame game;

    // 2. The settings. A real server reads them with `ResolveConfig` from a file and the command line.
    server::ServerConfig config;
    config.shard_id = 5;
    config.tick_rate_hz = 30;
    config.max_players = 8;

    // 3. A network in memory and a logger that says nothing. A real server gives the host an ENet
    //    transport and a logger that writes to the standard output (`server::StdoutSink()`).
    SimulatedNetwork network(NetworkConditions{});
    server::Logger log(server::LogLevel::Info, [](const std::string&) {});

    // 4. The host builds the world the game describes and owns the tick loop.
    server::ServerHost host(config, game, network.Server(), log);

    // 5. A player: a client on the other end of the network.
    ClientReplica client(*network.AddClient(), game.Schema());

    // 6. A real server calls `host.Run()`, which ticks at the configured rate until a stop is
    //    requested. Here the ticks are run by hand, so the test does not have to wait.
    for (uint64_t tick = 0; tick < 20; ++tick) {
        network.Advance(tick);
        client.Poll();
        host.Step();
    }

    // 7. Stopping hands what is pending to the transport and calls `OnShutdown` once.
    host.Shutdown();

    const uint32_t* quantized = client.WordsOf(game.mob);
    TESSERA_CHECK(client.State() == ClientState::Connected);
    TESSERA_CHECK(client.VisibleCount() == 1);
    TESSERA_CHECK(game.mob.shard() == 5); // the shard id of the server is in the id of the entity
    // x = 120.5 m is 512,050 steps from -5,000 m
    TESSERA_CHECK(quantized != nullptr && quantized[0] == 512'050);
    TESSERA_CHECK(game.stopped);
}
```

**The example program.** `tessera_example_server` is a small game on a real port: it makes entities that walk and
bounce in a square, and a client built on this library that connects to it sees them. Run it with
`tessera_example_server --port=7777 --tick_rate=30`, or with `--config=server.cfg`, and stop it with Ctrl+C. It exits
with 0 after a stop, with 2 for a bad setting (the message names the key) and with 1 for anything else that stops it
from starting, such as a port that is already in use. Copy `server/example/` as the starting point for your own server.

**Where it has been run.** It was built and tested locally on Windows with MSVC, and in an Ubuntu 24.04 container
with GCC 13 and Clang 18, in Release and Debug. The repository also has a CI workflow that builds and tests it on Ubuntu (GCC and Clang) and Windows (MSVC).

## Known limits

- One server process, one grid and one set of tables per host. The shard id is a number in the entity ids; nothing moves
  entities between servers.
- The simulated network is an approximation (see above). The ENet transport has only been run on localhost, with no
  packet loss and no latency, and only on Windows so far.
- A forged but well-formed message is accepted (see "What the contract does not cover").
- A large message is lost far more often than a small one, which is why a state buffer is limited to 1,100 bytes
  by default: a player who joins a busy area gets its first state over several buffers instead of one.
- The wait before a resend has a resolution of one tick, and it follows an average, so a player whose connection
  suddenly gets much slower is sent some entities again too soon for a few seconds.
- A buffer is written against the state the player last confirmed. A player who stops confirming for longer than
  `max_baseline_age_ticks` is sent entities in full, which costs more of its budget.
- A player who reconnects starts with a full bucket, like a new one. The budget limits what a player is sent on one
  connection, not what an address is sent over several.
- The priority knows how long an entity has waited and the weight of its type, not how far it is from the player.
  Sending what is near more often than what is far is not built yet.

## Coming next

The game telling the core which input it applied, priority by distance, compensation of lag on the server and a gap limit that each game can set.

## Example

A server, one entity, one player and a lossy network, in a loop of ticks.

```cpp
#include <cstdint>
#include <span>

#include "tessera/net/client_replica.hpp"
#include "tessera/net/entity_table.hpp"
#include "tessera/net/job_system.hpp"
#include "tessera/net/replication_server.hpp"
#include "tessera/net/spatial_grid.hpp"
#include "tessera/net/transport/simulated_network.hpp"

using namespace tessera::net;

// 1. The columns of one entity type, as its entity table keeps them.
struct MobColumns {
    float x[kPageSlots];
    float y[kPageSlots];
    float z[kPageSlots];
    float yaw[kPageSlots];
    int32_t health[kPageSlots];
};

// 2. Say which properties of type 1 are replicated, and how precisely.
ReplicationSchema schema;
schema.AddType(
    1, {PropertyDescriptor::Position(TESSERA_COLUMN(MobColumns, x), TESSERA_COLUMN(MobColumns, y),
                                     TESSERA_COLUMN(MobColumns, z), 0.01f,
                                     5000.0f), // 1 cm steps, up to 5 km from the origin
        PropertyDescriptor::Angle(TESSERA_COLUMN(MobColumns, yaw), 10), // 1,024 steps around the circle
        PropertyDescriptor::Integer(TESSERA_COLUMN(MobColumns, health), true, 0, 1000)});

// 3. The world: a table for the entities and a grid that knows where they are.
EntityTable<MobColumns> table(TableConfig{0, 1});
SpatialGrid grid(GridConfig{64.0f, 64.0f, 64.0f});

// 4. Players see entities of type 1 up to 150 m away (and keep them until 160 m).
RelevancyConfig relevancy;
relevancy.types[1] = TypeRelevancy{RelevancyMode::Spatial, 150.0f, 10.0f};

// 5. A network that loses 5% of what it carries and delays every message by up to two ticks. A real game
//    gives the server a transport that talks to real sockets instead; the rest stays the same.
NetworkConditions conditions;
conditions.loss = 0.05;
conditions.max_delay_ticks = 2;
SimulatedNetwork network(conditions);

// 6. The server. It owns the relevancy and replication engines and does the whole Network phase.
ThreadPoolJobSystem jobs(ThreadPoolJobSystem::DefaultWorkerCount());
RelevancyGroups groups;
ServerConfig config;
config.max_connections = 8;
config.max_visible_per_connection = 1024;
ReplicationServer server(config, relevancy, schema, grid, groups, jobs, network.Server());

// 7. Tell the relevancy engine where each player is looking from, as soon as the player is connected.
Observer eye{0.0f, 0.0f, 0.0f};
server.SetCallbacks(
    [&](ConnectionId id) { server.Relevancy().SetObservers(id, std::span<const Observer>(&eye, 1)); },
    [](ConnectionId) {});

// 8. Create an entity, write its columns, flag it as changed and tell the grid where it is.
const EntityId mob = table.Create();
const auto where = table.Find(mob);
MobColumns& columns = table.Columns(where->page);
columns.x[where->slot] = 120.5f;
columns.y[where->slot] = 0.0f;
columns.z[where->slot] = -40.25f;
columns.yaw[where->slot] = 1.0f;
columns.health[where->slot] = 80;
table.MarkDirty(mob);
grid.Insert(mob, 120.5f, 0.0f, -40.25f);

// 9. A player: a client on the other end of the network. It connects and says hello by itself.
ClientReplica client(*network.AddClient(), schema);

// 10. Every tick: the network delivers what is due, the client reads what arrived, and the server runs
// its
//     Network phase (quantize what changed, then update). Both sides confirm and resend by themselves.
for (uint64_t tick = 0; tick < 60; ++tick) {
    network.Advance(tick);
    client.Poll();
    server.Refresh(table);
    server.Update(tick);
}

const uint32_t* quantized = client.WordsOf(mob); // the position, angle and health as whole numbers
TESSERA_CHECK(client.State() == ClientState::Connected);
TESSERA_CHECK(client.VisibleCount() == 1);
TESSERA_CHECK(quantized != nullptr &&
              quantized[0] == 512'050); // x = 120.5 m is 512,050 steps from -5,000 m
```
