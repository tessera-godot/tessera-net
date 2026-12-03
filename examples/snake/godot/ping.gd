# SPDX-License-Identifier: Apache-2.0
# Measures the round trip of the inputs of the client: how long passes between sending an input and reading, on the
# head of the snake, that the server has used it. It reads no clock and touches no network: the times come in as
# arguments, in milliseconds, so check_snake.gd can test it without a connection.
class_name PingTracker
extends RefCounted

# The samples that the average and the worst value are made from: 4 seconds at 30 inputs a second.
const WINDOW := 120
# The inputs that wait for their answer, at most: the oldest is forgotten when there are more.
const MAX_PENDING := 300
# An input that has not come back after this long is given up as lost.
const GIVE_UP_MS := 2000

var lost := 0  # the inputs given up since the last reset

var _pending := []  # [sequence, time sent in ms], the oldest first
var _samples := []  # the last round trips, in ms, the oldest first
var _last_ack := 0


# An input went out. A sequence below 1 is not one the client could have sent.
func sent(sequence: int, now_ms: int) -> void:
	if sequence < 1:
		return
	_pending.append([sequence, now_ms])
	if _pending.size() > MAX_PENDING:
		_pending.pop_front()


# The head now carries this `ack`. Returns the round trip of the input it answers, in ms, or -1 when nothing was
# measured: the ack is 0, it is the one that was read last (the same state, read again), or it matches no input that
# is waiting.
func acked(ack: int, now_ms: int) -> int:
	if ack == 0 or ack == _last_ack:
		return -1
	# The newest input with this ack: the numbers go round, and an old input may have the same one.
	var index := _pending.size() - 1
	while index >= 0 and SnakeLogic.ack_of(_pending[index][0]) != ack:
		index -= 1
	if index < 0:
		return -1
	var sample: int = now_ms - _pending[index][1]
	# The older inputs are not lost: the ack of a later one only shows that a later state came.
	_pending = _pending.slice(index + 1)
	_last_ack = ack
	_samples.append(sample)
	if _samples.size() > WINDOW:
		_samples.pop_front()
	return sample


# Gives up the inputs that have waited for too long.
func expire(now_ms: int) -> void:
	var waiting := []
	for entry in _pending:
		if now_ms - entry[1] > GIVE_UP_MS:
			lost += 1
		else:
			waiting.append(entry)
	_pending = waiting


# Forgets the inputs that wait, without counting them as lost: the head came or went, and the ack cannot be read.
func clear_pending() -> void:
	_pending.clear()


# Forgets everything, for a new connection.
func reset() -> void:
	_pending.clear()
	_samples.clear()
	_last_ack = 0
	lost = 0


# How many inputs wait for their answer.
func pending_count() -> int:
	return _pending.size()


# How many round trips the average and the worst value are made from.
func count() -> int:
	return _samples.size()


# The average of the last round trips in ms, or -1.0 when there are none.
func average_ms() -> float:
	if _samples.is_empty():
		return -1.0
	var total := 0
	for sample in _samples:
		total += sample
	return float(total) / _samples.size()


# The longest of the last round trips in ms, or -1 when there are none.
func worst_ms() -> int:
	if _samples.is_empty():
		return -1
	return _samples.max()
