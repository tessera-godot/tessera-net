# SPDX-License-Identifier: Apache-2.0
# The clock that the other heads are shown by. It runs a little behind the newest state that has arrived, so that there are
# states to move between, at the speed of the ticks of the server, and it is nudged a tenth faster or slower to keep
# the right distance behind. It can go past the newest state, for a limited time, when no new one comes: the head is
# then guessed (see HeadTrack), which is better than standing still. It knows nothing about the network or the
# nodes: the arrivals and the time come in as arguments.
class_name Playout
extends RefCounted

# The clock runs this much faster, or slower, to get to its place.
const RATE_ADJUST := 0.1
# A clock that is further behind its place than this many ticks goes to it at once.
const RESYNC_TICKS := 4.0
# How far from its place the clock may be before it is nudged, in ticks. The place is the delay and three quarters of a tick behind the
# newest state: the states come a tick apart, so the distance to the newest one goes up and down by a tick, and this leaves
# room for that and for a frame.
const BAND_TICKS := 0.75
# The place of the clock is this many ticks further behind the newest state than the delay: the distance to the newest state goes up
# and down by a tick as the states come, and this puts the middle of that in the delay.
const PLACE_MARGIN_TICKS := 0.75

# How many ticks past the newest state the clock may go.
var max_extrapolation_ticks := 9.0
var stalls := 0  # the times that the clock got to that limit
var rewinds := 0  # the times that the clock went back after the newest state turned out to be older than where it had got to
var resyncs := 0  # the times that the clock went forward at once, because it was too far behind

var _running := false
var _newest := 0
var _clock := 0.0
var _delay := 2.0
var _at_limit := false


# The delay, in ticks, that the clock keeps behind the newest state. It gets there by running faster or slower.
func set_delay(ticks: float) -> void:
	_delay = ticks


# A state of this tick has arrived (the newest of those that came together).
func on_arrival(newest_tick: int) -> void:
	if not _running:
		_running = true
		_newest = newest_tick
		_clock = _place()
		return
	if newest_tick <= _newest:
		return
	var was_past := _clock > float(_newest)
	_newest = newest_tick
	var error := _clock - _place()
	if error < -RESYNC_TICKS:
		_clock = _place()
		resyncs += 1
	elif was_past and error > 1.0 + BAND_TICKS:
		# The clock went past the newest state and the next one is not as far along as it was guessed: the server stopped, and
		# did not run the ticks that it missed. It comes back.
		_clock = _place()
		rewinds += 1


# `dt` seconds go by.
func advance(dt: float) -> void:
	if not _running or not is_finite(dt) or dt <= 0.0:
		return
	var error := _clock - _place()
	var rate := 1.0
	if error > BAND_TICKS and _clock <= float(_newest):
		rate = 1.0 - RATE_ADJUST
	elif error < -BAND_TICKS:
		rate = 1.0 + RATE_ADJUST
	_clock += dt * SnakeLogic.TICK_RATE * rate
	var limit := float(_newest) + maxf(max_extrapolation_ticks, 0.0)
	if _clock > limit:
		_clock = limit
		if not _at_limit:
			stalls += 1
			_at_limit = true
	else:
		_at_limit = false


# The tick that the heads are shown at, with a fraction.
func display_tick() -> float:
	return _clock


# How many ticks the clock is behind the newest state.
func lag_ticks() -> float:
	return float(_newest) - _clock if _running else 0.0


# How many ticks the clock is past the newest state.
func extrapolating_ticks() -> float:
	return maxf(0.0, _clock - float(_newest)) if _running else 0.0


func is_running() -> bool:
	return _running


func newest_tick() -> int:
	return _newest


func reset() -> void:
	_running = false
	_newest = 0
	_clock = 0.0
	_at_limit = false
	stalls = 0
	rewinds = 0
	resyncs = 0


func _place() -> float:
	return float(_newest) - _delay - PLACE_MARGIN_TICKS
