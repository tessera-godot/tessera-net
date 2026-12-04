# SPDX-License-Identifier: Apache-2.0
# A small displacement that fades out. When what is shown has to move somewhere else at once (a state that came late, a
# clock that went back), the difference is added here instead: the thing is drawn at its new place plus this
# displacement, and the displacement fades with time, so it slides to the new place instead of jumping. A difference
# that is too big to hide is not slid: the thing goes straight to the new place.
class_name Correction
extends RefCounted

# A displacement under this many meters is nothing.
const ZERO_BELOW := 0.001

var _tau := 0.15
var _snap_distance := 2.0
var _offset := Vector2.ZERO


# `tau_seconds` is how long the displacement takes to fall to 1 over e (about a third) of what it was, and
# `snap_distance` the most it can be, in meters.
func _init(tau_seconds: float, snap_distance: float) -> void:
	_tau = tau_seconds
	_snap_distance = snap_distance


# Adds a difference to the displacement. Returns false, and leaves no displacement, when the result is over the limit: the
# caller shows the thing at its new place and does not slide it.
func add(delta: Vector2) -> bool:
	var total := _offset + delta
	if total.length() > _snap_distance:
		_offset = Vector2.ZERO
		return false
	_offset = total
	return true


# `dt` seconds pass. The displacement falls the same way at any frame rate.
func step(dt: float) -> void:
	if not is_finite(dt) or dt <= 0.0:
		return
	_offset *= exp(-dt / _tau)
	if _offset.length() < ZERO_BELOW:
		_offset = Vector2.ZERO


func value() -> Vector2:
	return _offset


func clear() -> void:
	_offset = Vector2.ZERO
