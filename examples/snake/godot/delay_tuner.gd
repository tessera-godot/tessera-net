# SPDX-License-Identifier: Apache-2.0
# Chooses how far in the past the other heads are shown, from how late the states of the server arrive. States come one a
# tick, but the network and the server make them late by different amounts, and sometimes a few come at once after a
# pause. A delay that is as long as the worst lateness of the last second hides it; a shorter one shows the heads closer to now.
# The delay goes up at once when the lateness does, and comes down slowly, so that one calm second does not take the
# protection away. It knows nothing about the network or the clock: the time of each arrival comes in as an argument.
class_name DelayTuner
extends RefCounted

const MIN_DELAY_TICKS := 2
const MAX_DELAY_TICKS := 8
const TICK_MS := 1000.0 / SnakeLogic.TICK_RATE
# What is added to the lateness that was seen, in ms.
const MARGIN_MS := 20.0
# The delay waits this long after it went up before it comes down, and then comes down by one tick this often.
const HOLD_SECONDS := 2.0
const DECAY_SECONDS := 1.0
# The fastest arrival of the last BASE_WINDOW_SECONDS is the time that the network takes without any queue, and the lateness
# is how much more than that an arrival took; the worst lateness of the last PEAK_WINDOW_SECONDS is what is covered.
const BASE_WINDOW_SECONDS := 10.0
const PEAK_WINDOW_SECONDS := 1.0

var _target := MIN_DELAY_TICKS
var _lateness_ms := 0.0
var _last_rise_ms := -1000000000
var _last_fall_ms := -1000000000
var _fastest := SlidingExtreme.new(false, BASE_WINDOW_SECONDS * 1000.0)
var _slowest := SlidingExtreme.new(true, PEAK_WINDOW_SECONDS * 1000.0)


# States up to `newest_tick` arrived at `now_ms` (of Time.get_ticks_msec()), `new_ticks` of them at once. When several come
# together the oldest is the one that waited longest, and it is the one that counts.
func arrived(now_ms: int, newest_tick: int, new_ticks: int) -> void:
	var oldest := newest_tick - maxi(new_ticks, 1) + 1
	var transit := float(now_ms) - float(oldest) * TICK_MS
	_fastest.add(float(now_ms), transit)
	_slowest.add(float(now_ms), transit)
	var base := _fastest.extreme()
	_lateness_ms = transit - base
	var wanted := clampi(ceili((_slowest.extreme() - base + MARGIN_MS) / TICK_MS), MIN_DELAY_TICKS, MAX_DELAY_TICKS)
	if wanted > _target:
		_target = wanted
		_last_rise_ms = now_ms
	elif wanted < _target and now_ms - _last_rise_ms >= int(HOLD_SECONDS * 1000.0) and now_ms - _last_fall_ms >= int(DECAY_SECONDS * 1000.0):
		_target = maxi(wanted, _target - 1)
		_last_fall_ms = now_ms


# The states stop being comparable with the ones before (a long pause, or a head that came back as a new one, so the ticks that went
# by are not known): what was learnt about the time that they take is forgotten, and the delay that was wanted stays.
func restart() -> void:
	_fastest = SlidingExtreme.new(false, BASE_WINDOW_SECONDS * 1000.0)
	_slowest = SlidingExtreme.new(true, PEAK_WINDOW_SECONDS * 1000.0)
	_lateness_ms = 0.0


# The delay to show the heads at, in ticks, from 2 to 8.
func target_delay_ticks() -> int:
	return _target


# How much later than the fastest arrival the last one was, in ms.
func lateness_ms() -> float:
	return _lateness_ms


# The smallest or the largest value of what was added in the last `span_ms`, kept the cheap way: values that can never be the
# answer again are dropped as new ones come in.
class SlidingExtreme:
	var _keep_max: bool
	var _span_ms: float
	var _times := PackedFloat64Array()
	var _values := PackedFloat64Array()
	var _first := 0

	func _init(keep_max: bool, span_ms: float) -> void:
		_keep_max = keep_max
		_span_ms = span_ms

	func add(now_ms: float, value: float) -> void:
		while _times.size() > _first and (_values[_values.size() - 1] <= value if _keep_max else _values[_values.size() - 1] >= value):
			_times.remove_at(_times.size() - 1)
			_values.remove_at(_values.size() - 1)
		_times.append(now_ms)
		_values.append(value)
		while _first < _times.size() - 1 and now_ms - _times[_first] > _span_ms:
			_first += 1
		if _first >= 64:
			_times = _times.slice(_first)
			_values = _values.slice(_first)
			_first = 0

	func extreme() -> float:
		return _values[_first] if _values.size() > _first else 0.0
