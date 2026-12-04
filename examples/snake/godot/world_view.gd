# SPDX-License-Identifier: Apache-2.0
# Draws the arena seen from above, with circles and lines: the floor, the red wall around it, the food, and the snakes
# as chains of touching circles with a head that has two eyes. It only reads what main.gd keeps (main.entities, the
# positions it picks, and the body of your own snake, which it lays along the head); nothing here talks to the network.
# A second node, Glow, draws a soft light behind everything.
extends Node2D

const FLOOR_COLOR := Color(0.07, 0.08, 0.12)
const WALL_COLOR := Color(1.0, 0.15, 0.15)
# A snake of any size is drawn with the radius that SnakeLogic gives for its score: the head looks a little bigger than it
# is, because dying is decided by the rules and not by how it looks.
const GLOW_SCALE := 1.9
const GLOW_ALPHA := 0.16
const OWN_GLOW_ALPHA := 0.22
# Three passes of the wall, wide and faint to narrow and bright: the width in meters and the opacity.
const WALL_GLOW_PASSES := [[3.0, 0.10], [1.2, 0.25], [0.4, 0.9]]
const WALL_WIDTH := 0.25
const NAME_SIZE_METERS := 0.9
const NAME_FONT_PIXELS := 18

var main: Node = null

# What is drawn this frame, collected once in _process so that the body and the glow draw the same things.
var segment_positions := PackedVector2Array()
var segment_radii := PackedFloat32Array()
var segment_colors := PackedColorArray()
var segment_own := PackedByteArray()
var food_positions := PackedVector2Array()
var food_radii := PackedFloat32Array()
var food_colors := PackedColorArray()
var food_glow_scales := PackedFloat32Array()
var food_glow_alphas := PackedFloat32Array()
var head_positions := PackedVector2Array()
var head_radii := PackedFloat32Array()
var head_scales := PackedFloat32Array()
var head_headings := PackedFloat32Array()
var head_colors := PackedColorArray()
var head_own := PackedByteArray()
var head_names: Array[String] = []
var view := Rect2()

@onready var glow: Node2D = $Glow


func _ready() -> void:
	main = get_parent()
	glow.show_behind_parent = true
	glow.draw.connect(_draw_glow)


func _process(_delta: float) -> void:
	if main == null:
		return
	_collect()
	queue_redraw()
	glow.queue_redraw()


func _collect() -> void:
	view = main.view_rect().grow(2.0)
	segment_positions.clear()
	segment_radii.clear()
	segment_colors.clear()
	segment_own.clear()
	food_positions.clear()
	food_radii.clear()
	food_colors.clear()
	food_glow_scales.clear()
	food_glow_alphas.clear()
	head_positions.clear()
	head_radii.clear()
	head_scales.clear()
	head_headings.clear()
	head_colors.clear()
	head_own.clear()
	head_names.clear()
	var scores := {}  # the score of each owner, asked once a frame
	for id in main.entities:
		var info: Dictionary = main.entities[id]
		var where = main.shown_position(id)
		if where == null or not view.has_point(where):
			continue
		match info["kind"]:
			SnakeLogic.KIND_SEGMENT:
				if info["owner"] == main.own_owner:
					continue  # the body of your own snake is drawn from main.own_body_points() below
				segment_positions.append(where)
				segment_radii.append(SnakeLogic.segment_radius(_score_of(info["owner"], scores)))
				segment_colors.append(SnakeLogic.owner_color(info["owner"]))
				segment_own.append(1 if info["owner"] == main.own_owner else 0)
			SnakeLogic.KIND_FOOD:
				var value = main.client.get_property(id, "value")
				var dropped_by = main.client.get_property(id, "dropped_by")
				var style := SnakeLogic.food_style(int(value) if value != null else 1, int(dropped_by) if dropped_by != null else 0, id)
				food_positions.append(where)
				food_radii.append(style["radius"])
				food_colors.append(style["color"])
				food_glow_scales.append(style["glow_scale"])
				food_glow_alphas.append(style["glow_alpha"])
			SnakeLogic.KIND_HEAD:
				var heading = main.shown_heading(id)
				var score := _score_of(info["owner"], scores)
				head_positions.append(where)
				head_radii.append(SnakeLogic.head_visual_radius(score))
				head_scales.append(SnakeLogic.radius_scale(score))
				head_headings.append(float(heading) if heading != null else 0.0)
				head_colors.append(SnakeLogic.owner_color(info["owner"]))
				head_own.append(1 if id == main.own_head else 0)
				head_names.append(_name_of(info["owner"]))
	var own_body: PackedVector2Array = main.own_body_points()
	if not own_body.is_empty():
		var own_radius := SnakeLogic.segment_radius(_score_of(main.own_owner, scores))
		var own_color := SnakeLogic.owner_color(main.own_owner)
		for point in own_body:
			if view.has_point(point):
				segment_positions.append(point)
				segment_radii.append(own_radius)
				segment_colors.append(own_color)
				segment_own.append(1)


# The score of an owner, asked of main.gd once for each owner in a frame.
func _score_of(owner_id: int, scores: Dictionary) -> int:
	if not scores.has(owner_id):
		scores[owner_id] = main.score_of(owner_id)
	return scores[owner_id]


# What is written over a head: the name its blip shows, or "Player N" until the server has one.
func _name_of(owner_id: int) -> String:
	var code := 0
	var blip: int = main.blips.get(owner_id, -1)
	if blip >= 0:
		var value = main.client.get_property(blip, "name")
		code = int(value) if value != null else 0
	return SnakeLogic.display_name(owner_id, code)


func _draw() -> void:
	var half := SnakeLogic.HALF_SIZE
	draw_rect(Rect2(-half, -half, 2.0 * half, 2.0 * half), FLOOR_COLOR)
	_draw_wall(self, [[WALL_WIDTH, 1.0]])
	for i in food_positions.size():
		_draw_ball(self, food_positions[i], food_radii[i], food_colors[i])
	for i in segment_positions.size():
		_draw_ball(self, segment_positions[i], segment_radii[i], segment_colors[i])
	# The heads last, so that the head of a snake is on top of the body of another.
	for i in head_positions.size():
		_draw_ball(self, head_positions[i], head_radii[i], head_colors[i])
		_draw_eyes(head_positions[i], head_headings[i], head_radii[i] / SnakeLogic.HEAD_BASE_VISUAL_RADIUS)
	# The name over your own head is the label of the hud, which also has your score.
	for i in head_positions.size():
		if head_own[i] == 0:
			_draw_name(head_positions[i], head_names[i], head_scales[i])


func _draw_glow() -> void:
	_draw_wall(glow, WALL_GLOW_PASSES.slice(0, 2))
	for i in food_positions.size():
		var tint := food_colors[i]
		glow.draw_circle(food_positions[i], food_radii[i] * food_glow_scales[i], Color(tint, food_glow_alphas[i]))
	for i in segment_positions.size():
		var alpha := OWN_GLOW_ALPHA if segment_own[i] == 1 else GLOW_ALPHA
		glow.draw_circle(segment_positions[i], segment_radii[i] * GLOW_SCALE, Color(segment_colors[i], alpha))
	for i in head_positions.size():
		var alpha := OWN_GLOW_ALPHA if head_own[i] == 1 else GLOW_ALPHA
		glow.draw_circle(head_positions[i], head_radii[i] * GLOW_SCALE, Color(head_colors[i], alpha))


# The wall is the border of the world. Only the part that is near the camera is drawn: the whole of it is 1600 m.
func _draw_wall(canvas: CanvasItem, passes: Array) -> void:
	var half := SnakeLogic.HALF_SIZE
	var from := clampf(view.position.x, -half, half)
	var to := clampf(view.end.x, -half, half)
	var from_z := clampf(view.position.y, -half, half)
	var to_z := clampf(view.end.y, -half, half)
	for pass_info in passes:
		var color := Color(WALL_COLOR, pass_info[1])
		var width: float = pass_info[0]
		canvas.draw_line(Vector2(from, -half), Vector2(to, -half), color, width)
		canvas.draw_line(Vector2(from, half), Vector2(to, half), color, width)
		canvas.draw_line(Vector2(-half, from_z), Vector2(-half, to_z), color, width)
		canvas.draw_line(Vector2(half, from_z), Vector2(half, to_z), color, width)
	if passes.size() == 2:
		# The sharp line of the wall goes on the glow too, so that it shines as well as glows.
		_draw_wall(glow, [WALL_GLOW_PASSES[2]])


# A smooth ball: the circle, and a small light spot up and to the left.
func _draw_ball(canvas: CanvasItem, center: Vector2, radius: float, color: Color) -> void:
	canvas.draw_circle(center, radius, color)
	canvas.draw_circle(center + Vector2(-0.15, -0.15) * (radius / SnakeLogic.SEGMENT_BASE_RADIUS), radius * 0.45, Color(color.lightened(0.5), 0.6))


# The eyes are placed and sized for the head of a new snake, and `grown` is how many times bigger the head is.
func _draw_eyes(center: Vector2, heading: float, grown: float) -> void:
	var front := Vector2(cos(heading), sin(heading))
	var side := Vector2(-sin(heading), cos(heading))
	for direction in [-1.0, 1.0]:
		var eye: Vector2 = center + (front * 0.3 + side * 0.28 * direction) * grown
		draw_circle(eye, 0.18 * grown, Color.WHITE)
		draw_circle(eye + front * 0.05 * grown, 0.09 * grown, Color.BLACK)


# The name goes over the head, small. The text is drawn in pixels, so it is scaled down to meters first.
func _draw_name(center: Vector2, text: String, grown: float) -> void:
	var scale_factor := NAME_SIZE_METERS / NAME_FONT_PIXELS
	var font := ThemeDB.fallback_font
	var width := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, NAME_FONT_PIXELS).x
	draw_set_transform(center + Vector2(0.0, -SnakeLogic.name_height(grown)), 0.0, Vector2(scale_factor, scale_factor))
	draw_string(font, Vector2(-width / 2.0, 0.0), text, HORIZONTAL_ALIGNMENT_LEFT, -1, NAME_FONT_PIXELS, Color(1, 1, 1, 0.8))
	draw_set_transform(Vector2.ZERO, 0.0, Vector2.ONE)
