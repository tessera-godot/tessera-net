# SPDX-License-Identifier: Apache-2.0
# The path that the head of your snake has walked, and the body laid along it: segment i is the point that is i *
# spacing meters behind the head, measured along the path. It is the rule that the server uses for every snake
# (World::LayBodyAlongTrail), so a body laid here from the head that is shown sits where the server will put it, instead of
# being as old as the last state that came in.
class_name BodyTrail
extends RefCounted

# The longest body needs this much of the path (the same as the trail of the server).
const REACH := (SnakeLogic.MAX_SEGMENTS + 1) * SnakeLogic.SPACING
# A step of the head shorter than this is not a new point of the path: at 144 frames a second a head that walks 6 m/s
# makes steps of 4 cm. It also keeps the number of points under MAX_POINTS (REACH / MIN_STEP is about 1840).
const MIN_STEP := 0.07
const MAX_POINTS := 2048
# The part of the arrays that has been passed over is dropped once it is this long.
const COMPACT_AT := 512

var _points := PackedVector2Array()  # the path, the oldest point first; the points before _first are no longer needed
var _along := PackedFloat64Array()  # how far each point is from the first one, along the path
var _first := 0
var _head := Vector2.ZERO  # where the head is now, which is the last point of the path even when it has not made one


# A new snake: the path is a straight line behind the head, as long as the longest body needs (see World::MakeSnake).
func reset(head: Vector2, heading: float) -> void:
	clear()
	_points.append(head - Vector2.from_angle(heading) * REACH)
	_along.append(0.0)
	_points.append(head)
	_along.append(REACH)
	_head = head


# The head is here now. It becomes a point of the path only when it has walked MIN_STEP since the last point, but the body is
# always laid from where the head is.
func push(head: Vector2) -> void:
	if _points.size() == _first:
		_points.append(head)
		_along.append(0.0)
		_head = head
		return
	_head = head
	var last := _points.size() - 1
	var step := head.distance_to(_points[last])
	if step < MIN_STEP:
		return
	_points.append(head)
	_along.append(_along[last] + step)
	_drop_what_is_behind()


# The points of the body, from the first segment to the one numbered `count`: the segment i (from 1) is i * spacing meters
# behind the head along the path, and what the path is too short for waits at the end of it.
func lay(count: int, spacing: float) -> PackedVector2Array:
	var body := PackedVector2Array()
	if count <= 0 or _points.size() == _first:
		return body
	body.resize(count)
	var last := _points.size() - 1
	var piece := _head.distance_to(_points[last])
	var total := _along[last] + piece
	for i in count:
		body[i] = _point_at(total - float(i + 1) * spacing, last, piece)
	return body


# How many points the path has.
func point_count() -> int:
	return _points.size() - _first


# The length of the path, in meters, up to the head.
func length() -> float:
	if _points.size() == _first:
		return 0.0
	var last := _points.size() - 1
	return _along[last] - _along[_first] + _head.distance_to(_points[last])


func clear() -> void:
	_points.clear()
	_along.clear()
	_first = 0
	_head = Vector2.ZERO


# The point of the path at this distance from its first point, with the head as the end of it.
func _point_at(distance: float, last: int, piece: float) -> Vector2:
	if distance >= _along[last]:
		return _points[last] if piece <= 0.0 else _points[last].lerp(_head, (distance - _along[last]) / piece)
	if distance <= _along[_first]:
		return _points[_first]
	# The last point that is not past the distance, found by halving.
	var low := _first
	var high := last
	while high - low > 1:
		var middle := (low + high) / 2
		if _along[middle] <= distance:
			low = middle
		else:
			high = middle
	var span := _along[high] - _along[low]
	return _points[low] if span <= 0.0 else _points[low].lerp(_points[high], (distance - _along[low]) / span)


# What is further back than the longest body needs goes, and the arrays are made smaller now and then.
func _drop_what_is_behind() -> void:
	var last := _points.size() - 1
	while _first + 1 < last and (_along[last] - _along[_first + 1] >= REACH or last - _first + 1 > MAX_POINTS):
		_first += 1
	if _first >= COMPACT_AT:
		var base := _along[_first]
		_points = _points.slice(_first)
		_along = _along.slice(_first)
		for i in _along.size():
			_along[i] -= base
		_first = 0
