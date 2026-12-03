# SPDX-License-Identifier: Apache-2.0
# The panels over the arena: the score and the length of your snake, the leaderboard, the line about the connection,
# the label with your name over your head, and the screen of the death. It reads what main.gd keeps and draws it with
# controls; nothing here talks to the network. The minimap is a child of this node and draws itself.
class_name SnakeHud
extends CanvasLayer

const PANEL_FILL := Color(0.05, 0.07, 0.12, 0.78)
const PANEL_BORDER := Color(0.35, 0.45, 0.6, 0.6)
const OWN_ROW_FILL := Color(0.2, 0.45, 0.65, 0.45)
const MARGIN := 12

# Set by main.gd. Only these are read from it: state, last_score, own_owner, own_head, last_position,
# connection_line, show_stats, blip_entries() and stats_text().
var main: Node = null
var score_label: Label
var length_label: Label
var connection_label: Label
var stats_label: Label
var balloon: Label
var rows: Array[PanelContainer] = []
var row_dots: Array[ColorRect] = []
var row_places: Array[Label] = []
var row_names: Array[Label] = []
var row_scores: Array[Label] = []
var death_veil: ColorRect
var death_score: Label
var stats_visible := false
var own_box := make_box(OWN_ROW_FILL)
var empty_box := StyleBoxEmpty.new()
var row_is_own: Array[bool] = []


# A panel with the rounded dark box of the screens.
static func make_box(fill: Color) -> StyleBoxFlat:
	var box := StyleBoxFlat.new()
	box.bg_color = fill
	box.border_color = PANEL_BORDER
	box.set_border_width_all(1)
	box.set_corner_radius_all(10)
	box.content_margin_left = 10
	box.content_margin_right = 10
	box.content_margin_top = 6
	box.content_margin_bottom = 6
	return box


func _ready() -> void:
	# The nodes are made here, and not where the variables are, so that a hud that never enters the tree leaves
	# nothing behind.
	score_label = Label.new()
	length_label = Label.new()
	connection_label = Label.new()
	stats_label = Label.new()
	balloon = Label.new()
	death_veil = ColorRect.new()
	death_score = Label.new()
	_build_score_panel()
	_build_leaderboard()
	_build_balloon()
	_build_death_screen()
	stats_label.position = Vector2(MARGIN, 140)
	add_child(stats_label)


func _build_score_panel() -> void:
	var panel := PanelContainer.new()
	panel.add_theme_stylebox_override("panel", make_box(PANEL_FILL))
	panel.position = Vector2(MARGIN, MARGIN)
	var column := VBoxContainer.new()
	column.add_child(score_label)
	column.add_child(length_label)
	panel.add_child(column)
	add_child(panel)
	connection_label.position = Vector2(MARGIN, 82)
	add_child(connection_label)


func _build_leaderboard() -> void:
	var panel := PanelContainer.new()
	panel.add_theme_stylebox_override("panel", make_box(PANEL_FILL))
	# Anchored to the top right corner, and growing to the left as the lines get longer.
	panel.anchor_left = 1.0
	panel.anchor_right = 1.0
	panel.offset_right = -MARGIN
	panel.offset_top = MARGIN
	panel.grow_horizontal = Control.GROW_DIRECTION_BEGIN
	var column := VBoxContainer.new()
	column.add_theme_constant_override("separation", 2)
	var title := Label.new()
	title.text = "LEADERBOARD"
	column.add_child(title)
	for i in SnakeLogic.LEADERBOARD_LINES:
		var row := PanelContainer.new()
		row.custom_minimum_size = Vector2(230, 20)
		row.add_theme_stylebox_override("panel", StyleBoxEmpty.new())
		var line := HBoxContainer.new()
		var dot := ColorRect.new()
		dot.custom_minimum_size = Vector2(10, 10)
		dot.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		var place := Label.new()
		place.custom_minimum_size = Vector2(22, 0)
		var shown_name := Label.new()
		shown_name.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		var points := Label.new()
		points.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
		points.custom_minimum_size = Vector2(56, 0)
		for part in [dot, place, shown_name, points]:
			line.add_child(part)
		row.add_child(line)
		column.add_child(row)
		rows.append(row)
		row_is_own.append(false)
		row_dots.append(dot)
		row_places.append(place)
		row_names.append(shown_name)
		row_scores.append(points)
	panel.add_child(column)
	add_child(panel)


func _build_balloon() -> void:
	balloon.add_theme_stylebox_override("normal", make_box(Color(0.03, 0.04, 0.08, 0.8)))
	balloon.visible = false
	add_child(balloon)


func _build_death_screen() -> void:
	death_veil.color = Color(0.0, 0.0, 0.0, 0.5)
	death_veil.set_anchors_preset(Control.PRESET_FULL_RECT)
	death_veil.mouse_filter = Control.MOUSE_FILTER_IGNORE
	death_veil.visible = false
	var column := VBoxContainer.new()
	column.anchor_left = 0.5
	column.anchor_right = 0.5
	column.anchor_top = 0.5
	column.anchor_bottom = 0.5
	column.grow_horizontal = Control.GROW_DIRECTION_BOTH
	column.grow_vertical = Control.GROW_DIRECTION_BOTH
	column.alignment = BoxContainer.ALIGNMENT_CENTER
	var title := Label.new()
	title.text = "You died"
	title.add_theme_font_size_override("font_size", 56)
	title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	death_score.add_theme_font_size_override("font_size", 28)
	death_score.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	var hint := Label.new()
	hint.text = "A new snake is on its way"
	hint.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	for part in [title, death_score, hint]:
		column.add_child(part)
	death_veil.add_child(column)
	add_child(death_veil)


func _process(_delta: float) -> void:
	if main != null:
		update_from(main)


func _unhandled_key_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_F3:
		stats_visible = not stats_visible


# Shows what `source` says. Called every frame by _process; the tests call it with a stand-in for main.gd.
func update_from(source: Node) -> void:
	var score: int = source.last_score
	score_label.text = "SCORE  %d" % score
	length_label.text = "LENGTH  %d" % SnakeLogic.length_for_score(score)
	connection_label.text = source.connection_line
	# The line is one row for --stats; here each group of it gets a row of its own.
	stats_label.text = source.stats_text().replace(" | ", "\n") if (stats_visible or source.show_stats) else ""
	var entries: Array = source.blip_entries()
	var lines := SnakeLogic.leaderboard_rows(entries)
	for i in rows.size():
		var visible_row := i < lines.size()
		row_dots[i].visible = visible_row
		row_places[i].text = str(lines[i]["place"]) if visible_row else ""
		row_names[i].text = lines[i]["text"] if visible_row else ""
		row_scores[i].text = str(lines[i]["score"]) if visible_row else ""
		if visible_row:
			row_dots[i].color = SnakeLogic.owner_color(lines[i]["owner"])
		var own_row: bool = visible_row and lines[i]["owner"] == source.own_owner
		if own_row != row_is_own[i]:
			row_is_own[i] = own_row
			rows[i].add_theme_stylebox_override("panel", own_box if own_row else empty_box)
	var alive: bool = source.state == SnakeLogic.State.ALIVE
	balloon.visible = alive and source.own_head >= 0
	if balloon.visible:
		balloon.text = "%s  %d" % [source.player_name_text, score]
		var on_screen: Vector2 = get_viewport().get_canvas_transform() * (source.last_position + balloon_offset(score))
		balloon.position = on_screen - balloon.size / 2.0
	death_veil.visible = source.state == SnakeLogic.State.DEAD
	death_score.text = "Final score %d" % score


# Where the label of your name floats over the center of your head, in meters: higher as the head grows.
static func balloon_offset(score: int) -> Vector2:
	return Vector2(0.0, -SnakeLogic.balloon_height(SnakeLogic.radius_scale(score)))


# The rows of the leaderboard that are drawn as yours (for the tests).
func highlighted_rows() -> Array:
	var result := []
	for i in rows.size():
		if row_is_own[i]:
			result.append(i)
	return result
