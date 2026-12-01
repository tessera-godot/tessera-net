# SPDX-License-Identifier: Apache-2.0
# The screen where the player types a name before joining. A name is 1 to 10 letters, digits or underscores; with
# anything else the button stays off and the line below says what is allowed. Enter does what the button does.
extends CanvasLayer

signal submitted(player_name: String)

var veil: ColorRect
var line_edit: LineEdit
var button: Button
var error_label: Label


func _ready() -> void:
	veil = ColorRect.new()
	line_edit = LineEdit.new()
	button = Button.new()
	error_label = Label.new()
	veil.color = Color(0.0, 0.0, 0.0, 0.7)
	veil.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(veil)
	var panel := PanelContainer.new()
	panel.add_theme_stylebox_override("panel", SnakeHud.make_box(Color(0.05, 0.07, 0.12, 0.95)))
	panel.anchor_left = 0.5
	panel.anchor_right = 0.5
	panel.anchor_top = 0.5
	panel.anchor_bottom = 0.5
	panel.grow_horizontal = Control.GROW_DIRECTION_BOTH
	panel.grow_vertical = Control.GROW_DIRECTION_BOTH
	var column := VBoxContainer.new()
	column.custom_minimum_size = Vector2(300, 0)
	var title := Label.new()
	title.text = "Snake"
	title.add_theme_font_size_override("font_size", 36)
	title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	line_edit.max_length = SnakeLogic.NAME_MAX_CHARS
	line_edit.placeholder_text = "Your name"
	line_edit.text_changed.connect(_on_text_changed)
	line_edit.text_submitted.connect(_on_text_submitted)
	button.text = "Play"
	button.pressed.connect(_on_button_pressed)
	error_label.add_theme_color_override("font_color", Color(1.0, 0.45, 0.4))
	for part in [title, line_edit, button, error_label]:
		column.add_child(part)
	panel.add_child(column)
	veil.add_child(panel)
	visible = false


# Shows the screen with this name already typed in (the one remembered from last time, or "").
func open(initial_name: String) -> void:
	visible = true
	set_name_text(initial_name)
	line_edit.grab_focus()


# Types a text into the field, the way the keyboard would, and checks it.
func set_name_text(text: String) -> void:
	line_edit.text = text
	line_edit.caret_column = text.length()
	_on_text_changed(text)


func button_enabled() -> bool:
	return not button.disabled


func error_text() -> String:
	return error_label.text


func _on_text_changed(text: String) -> void:
	var problem := SnakeLogic.name_error(text)
	button.disabled = problem != ""
	# Nothing is said about a field that is still empty: the button is off, and that is enough.
	error_label.text = problem if text != "" else ""


func _on_text_submitted(text: String) -> void:
	_submit(text)


func _on_button_pressed() -> void:
	_submit(line_edit.text)


func _submit(text: String) -> void:
	if SnakeLogic.name_error(text) != "":
		return
	visible = false
	submitted.emit(text)
