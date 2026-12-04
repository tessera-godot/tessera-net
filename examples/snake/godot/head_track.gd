# SPDX-License-Identifier: Apache-2.0
# What is known about one head of another snake: its last states, each with the tick it belongs to, and where the head is at
# any moment of that time. Between two states it blends along the curve (the heading at each end says which way the head
# was going), and past the last state it goes on for a little as the rules of the server say, until a limit, because a
# state that is late is better guessed than waited for. It knows nothing about the network or the clock: the time comes
# in as an argument.
class_name HeadTrack
extends RefCounted

# How many states are kept for each head: half a second of ticks, which is more than the longest stretch that is blended.
const HISTORY := 16
# What is kept of a state: its tick, x, z, heading, and 1 if it is connected to the state before it.
const WIDTH := 5

var _data := PackedFloat64Array()
var _first := 0  # which slot holds the oldest state
var _count := 0


func _init() -> void:
	_data.resize(HISTORY * WIDTH)


# A state of the head at a tick. One that is not newer than the last is ignored.
func add(tick: int, position: Vector2, heading: float) -> void:
	var connected := 0.0
	if _count > 0:
		var last := _slot(_count - 1)
		if tick <= int(_data[last]):
			return
		var chord := Vector2(_data[last + 1], _data[last + 2]).distance_to(position)
		var turn := absf(wrapf(heading - _data[last + 3], -PI, PI))
		connected = 1.0 if SnakeLogic.is_plausible_move(chord, turn, tick - int(_data[last])) else 0.0
	if _count == HISTORY:
		_first = (_first + 1) % HISTORY
		_count -= 1
	var at := _slot(_count)
	_data[at] = tick
	_data[at + 1] = position.x
	_data[at + 2] = position.y
	_data[at + 3] = heading
	_data[at + 4] = connected
	_count += 1


# Where the head is at `display_tick`, as {"position", "heading", "extrapolated" (how many ticks past the last state), "held"
# (true once the limit has been reached)}; empty when no state is known. Past the last state the head goes on by the
# rule of the server for at most `max_extrapolation_ticks`, and 0 means that it waits at the last state.
func sample(display_tick: float, max_extrapolation_ticks: float) -> Dictionary:
	if _count == 0:
		return {}
	var newest := _slot(_count - 1)
	if display_tick >= _data[newest]:
		return _past_the_last(display_tick - _data[newest], max_extrapolation_ticks)
	if display_tick <= _data[_slot(0)]:
		return _state_at(_slot(0))
	for k in range(_count - 2, -1, -1):
		var older := _slot(k)
		if display_tick >= _data[older]:
			var newer := _slot(k + 1)
			if _data[newer + 4] == 0.0:
				return _state_at(older)
			return _blend(older, newer, display_tick)
	return _state_at(_slot(0))


func latest_tick() -> int:
	return -1 if _count == 0 else int(_data[_slot(_count - 1)])


func count() -> int:
	return _count


func clear() -> void:
	_first = 0
	_count = 0


func _slot(k: int) -> int:
	return ((_first + k) % HISTORY) * WIDTH


func _state_at(slot: int) -> Dictionary:
	return {"position": Vector2(_data[slot + 1], _data[slot + 2]), "heading": _data[slot + 3], "extrapolated": 0.0, "held": false}


# A cubic curve between two states that are connected: it leaves the first and arrives at the second in the direction that
# the head was looking, which is as long as the distance that the head walks in those ticks.
func _blend(older: int, newer: int, display_tick: float) -> Dictionary:
	var gap := _data[newer] - _data[older]
	var u := (display_tick - _data[older]) / gap
	var step := SnakeLogic.SPEED / SnakeLogic.TICK_RATE * gap
	var from := Vector2(_data[older + 1], _data[older + 2])
	var to := Vector2(_data[newer + 1], _data[newer + 2])
	var out := Vector2.from_angle(_data[older + 3]) * step
	var into := Vector2.from_angle(_data[newer + 3]) * step
	var u2 := u * u
	var u3 := u2 * u
	var position := from * (2.0 * u3 - 3.0 * u2 + 1.0) + out * (u3 - 2.0 * u2 + u) + to * (-2.0 * u3 + 3.0 * u2) + into * (u3 - u2)
	var turn := wrapf(_data[newer + 3] - _data[older + 3], -PI, PI)
	return {"position": position, "heading": wrapf(_data[older + 3] + turn * u, -PI, PI), "extrapolated": 0.0, "held": false}


# Past the last state: the head turns as it has been turning and walks, tick after tick, as MoveSnakes does.
func _past_the_last(ticks_past: float, max_extrapolation_ticks: float) -> Dictionary:
	var newest := _slot(_count - 1)
	var limit := maxf(max_extrapolation_ticks, 0.0)
	var ticks := minf(ticks_past, limit)
	var position := Vector2(_data[newest + 1], _data[newest + 2])
	var heading: float = _data[newest + 3]
	var turn_per_tick := _turn_per_tick()
	var step := SnakeLogic.SPEED / SnakeLogic.TICK_RATE
	var whole := floori(ticks)
	for i in whole:
		heading = wrapf(heading + turn_per_tick, -PI, PI)
		position += Vector2.from_angle(heading) * step
	var fraction := ticks - float(whole)
	if fraction > 0.0:
		var next_heading := wrapf(heading + turn_per_tick, -PI, PI)
		var next_position := position + Vector2.from_angle(next_heading) * step
		position = position.lerp(next_position, fraction)
		heading = wrapf(heading + wrapf(next_heading - heading, -PI, PI) * fraction, -PI, PI)
	return {"position": position, "heading": heading, "extrapolated": ticks, "held": ticks_past >= limit and ticks_past > 0.0}


# How much the heading turns in a tick, from the last two states if they are connected, never more than the rule allows.
func _turn_per_tick() -> float:
	if _count < 2:
		return 0.0
	var newest := _slot(_count - 1)
	if _data[newest + 4] == 0.0:
		return 0.0
	var before := _slot(_count - 2)
	var most := SnakeLogic.TURN_RATE / SnakeLogic.TICK_RATE
	return clampf(wrapf(_data[newest + 3] - _data[before + 3], -PI, PI) / (_data[newest] - _data[before]), -most, most)
