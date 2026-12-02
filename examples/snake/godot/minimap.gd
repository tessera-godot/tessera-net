# SPDX-License-Identifier: Apache-2.0
# The minimap: the whole world in a small square, with a dot for every snake (from the blips, which every player
# receives wherever the snake is), the part of the world the camera shows, and your own snake with a ring. Food is
# not shown. It reads what main.gd keeps; nothing here talks to the network.
extends Control

const PANEL_SIZE := 180.0
const MARGIN := 12.0
const FILL := Color(0.05, 0.07, 0.12, 0.78)
const BORDER := Color(0.35, 0.45, 0.6, 0.6)
const WORLD_BORDER := Color(1.0, 0.15, 0.15)
const VIEW_LINE := Color(0.85, 0.9, 1.0, 0.6)

# Set by main.gd. Only these are read from it: blip_entries(), view_rect(), own_owner, own_head, last_position.
var main: Node = null
var points_drawn := 0
var panel := StyleBoxFlat.new()


func _ready() -> void:
	custom_minimum_size = Vector2(PANEL_SIZE, PANEL_SIZE)
	set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_RIGHT, Control.PRESET_MODE_KEEP_SIZE, int(MARGIN))
	size = Vector2(PANEL_SIZE, PANEL_SIZE)
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	panel.bg_color = FILL
	panel.border_color = BORDER
	panel.set_border_width_all(1)
	panel.set_corner_radius_all(10)


func _process(_delta: float) -> void:
	queue_redraw()


# How many dots the last drawing made, one for each snake.
func point_count() -> int:
	return points_drawn


func _draw() -> void:
	points_drawn = 0
	if main == null:
		return
	var panel_size := Vector2(PANEL_SIZE, PANEL_SIZE)
	draw_style_box(panel, Rect2(Vector2.ZERO, panel_size))
	draw_rect(Rect2(Vector2.ZERO, panel_size).grow(-1.0), WORLD_BORDER, false, 1.0)
	var view: Rect2 = main.view_rect()
	var corner := SnakeLogic.minimap_point(view.position, panel_size)
	var far_corner := SnakeLogic.minimap_point(view.end, panel_size)
	draw_rect(Rect2(corner, far_corner - corner), VIEW_LINE, false, 1.0)
	for entry in main.blip_entries():
		var own: bool = entry["owner"] == main.own_owner
		var color := SnakeLogic.owner_color(entry["owner"])
		if own:
			# Your own dot is where your head is guessed to be: the blip of a snake moves only every 4 m.
			var where := SnakeLogic.minimap_point(main.last_position, panel_size)
			draw_circle(where, 3.5, color)
			draw_arc(where, 5.5, 0.0, TAU, 24, Color.WHITE, 1.5, true)
		else:
			draw_circle(SnakeLogic.minimap_point(entry["position"], panel_size), 2.0, color)
		points_drawn += 1
