# SPDX-License-Identifier: Apache-2.0
# Checks the Godot project of the snake example without a window: that the schema is the server's, that the
# numbers the client copied from the rules are the rules', and the plain functions of snake_logic.gd.
# Run by run_snake_godot.py, which passes what only the build knows (--server-hash=, --speed=, ...).
extends SceneTree

var failures := 0
var arguments := {}


func _initialize() -> void:
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--") and argument.contains("="):
			var parts := argument.substr(2).split("=", true, 1)
			arguments[parts[0]] = parts[1]
	_check_extension_and_schema()
	_check_copied_numbers()
	_check_steering()
	_check_prediction()
	_check_names()
	_check_screen_numbers()
	_check_growth()
	_check_name_file()
	_check_reconnection()
	_check_ping()
	_check_stats_line()
	_check_ping_in_main()
	_check_blip_without_a_name()
	_check_interpolation_delay()
	_check_scene()
	_check_scores_in_main()
	_check_own_body_in_main()
	_check_correction_settings()
	_check_heads_in_main()
	_check_body_trail()
	_check_correction()
	_check_ticks_between()
	_check_head_track()
	_check_delay_tuner()
	_check_delay_tuner_restart()
	_check_playout()
	await _check_screens()
	await _check_arena_drawing()
	_check_own_body_drawing()
	if failures > 0:
		print("SNAKE CHECK FAIL: %d" % failures)
		quit(1)
	else:
		print("SNAKE CHECK PASS")
		quit(0)


func _check(name: String, condition: bool, detail := "") -> void:
	if condition:
		print("OK ", name)
	else:
		failures += 1
		print("FAIL ", name, ": ", detail)


func _near(a: float, b: float, tolerance := 1e-4) -> bool:
	return absf(a - b) <= tolerance


func _check_extension_and_schema() -> void:
	_check("extension classes exist", ClassDB.class_exists("TesseraClient") and ClassDB.class_exists("TesseraSchema"))
	var schema := SnakeSchema.create()
	_check("schema is valid", schema != null and schema.is_valid())
	_check("schema hash is the one of the script", schema.get_hash() == SnakeSchema.HASH, "%d against %d" % [schema.get_hash(), SnakeSchema.HASH])
	_check("script hash is the one of the server's schema file", str(SnakeSchema.HASH) == arguments.get("server-hash", ""), "%s against %s" % [SnakeSchema.HASH, arguments.get("server-hash", "")])
	_check("blip type is 4", SnakeSchema.TYPE_BLIP == 4)


func _check_copied_numbers() -> void:
	_check("speed is the one of the rules", _near(SnakeLogic.SPEED, float(arguments.get("speed", "-1"))), "%s against %s" % [SnakeLogic.SPEED, arguments.get("speed")])
	_check("turn rate is the one of the rules", _near(SnakeLogic.TURN_RATE, float(arguments.get("turn-rate", "-1"))), "%s against %s" % [SnakeLogic.TURN_RATE, arguments.get("turn-rate")])
	_check("points per segment is the one of the rules", SnakeLogic.POINTS_PER_SEGMENT == int(arguments.get("points-per-segment", "-1")), "%s against %s" % [SnakeLogic.POINTS_PER_SEGMENT, arguments.get("points-per-segment")])
	_check("max segments is the one of the rules", SnakeLogic.MAX_SEGMENTS == int(arguments.get("max-segments", "-1")), "%s against %s" % [SnakeLogic.MAX_SEGMENTS, arguments.get("max-segments")])
	_check("spacing is the one of the rules", _near(SnakeLogic.SPACING, float(arguments.get("spacing", "-1"))), "%s against %s" % [SnakeLogic.SPACING, arguments.get("spacing")])
	_check("max radius scale is the one of the rules", _near(SnakeLogic.MAX_RADIUS_SCALE, float(arguments.get("max-radius-scale", "-1"))), "%s against %s" % [SnakeLogic.MAX_RADIUS_SCALE, arguments.get("max-radius-scale")])
	_check("score for the full radius is the one of the rules", SnakeLogic.RADIUS_FULL_SCORE == int(arguments.get("radius-full-score", "-1")), "%s against %s" % [SnakeLogic.RADIUS_FULL_SCORE, arguments.get("radius-full-score")])
	_check("max view scale is the one of the rules", _near(SnakeLogic.MAX_VIEW_SCALE, float(arguments.get("max-view-scale", "-1"))), "%s against %s" % [SnakeLogic.MAX_VIEW_SCALE, arguments.get("max-view-scale")])
	_check("segment radius is the one of the rules", _near(SnakeLogic.SEGMENT_BASE_RADIUS, float(arguments.get("segment-radius", "-1"))), "%s against %s" % [SnakeLogic.SEGMENT_BASE_RADIUS, arguments.get("segment-radius")])
	_check("head radius is the one of the rules", _near(SnakeLogic.SEGMENT_BASE_RADIUS, float(arguments.get("head-radius", "-1"))) and SnakeLogic.HEAD_BASE_VISUAL_RADIUS >= SnakeLogic.SEGMENT_BASE_RADIUS, "%s against %s" % [SnakeLogic.SEGMENT_BASE_RADIUS, arguments.get("head-radius")])
	_check("half size of the world is the one of the rules", _near(SnakeLogic.HALF_SIZE, float(arguments.get("half-size", "-1"))), "%s against %s" % [SnakeLogic.HALF_SIZE, arguments.get("half-size")])
	_check("max view scale is one the rules accept (1 to 2)", SnakeLogic.MAX_VIEW_SCALE >= 1.0 and SnakeLogic.MAX_VIEW_SCALE <= 2.0, str(SnakeLogic.MAX_VIEW_SCALE))


func _check_steering() -> void:
	var k := SnakeLogic.key_direction
	_check("each key is a direction on the screen", k.call(true, false, false, false) == Vector2(0, -1) and k.call(false, true, false, false) == Vector2(0, 1) and k.call(false, false, true, false) == Vector2(-1, 0) and k.call(false, false, false, true) == Vector2(1, 0))
	_check("two keys make a diagonal and opposite keys cancel", k.call(true, false, false, true) == Vector2(1, -1) and k.call(false, true, true, false) == Vector2(-1, 1) and k.call(true, true, false, false) == Vector2.ZERO and k.call(false, false, false, false) == Vector2.ZERO)
	var toward_up := SnakeLogic.steer_byte(0.0, Vector2(0, -1))
	_check("a snake that looks right and is told up turns left", toward_up == 0xFF, str(toward_up))
	_check("a snake that looks left and is told up turns right", SnakeLogic.steer_byte(PI, Vector2(0, -1)) == 1)
	_check("a snake that looks down and is told left turns right", SnakeLogic.steer_byte(PI / 2.0, Vector2(-1, 0)) == 1 and SnakeLogic.steer_byte(PI / 2.0, Vector2(1, 0)) == 0xFF)
	# What the turn does on the screen: left makes the heading smaller, the head goes up when it was told up.
	var from_right := SnakeLogic.predict({"position": Vector3.ZERO, "heading": 0.0}, PackedByteArray([toward_up]), 1.0 / SnakeLogic.TICK_RATE)
	var from_left := SnakeLogic.predict({"position": Vector3.ZERO, "heading": PI}, PackedByteArray([SnakeLogic.steer_byte(PI, Vector2(0, -1))]), 1.0 / SnakeLogic.TICK_RATE)
	_check("the turn moves the head up on the screen, from either side", from_right["position"].z < 0.0 and from_left["position"].z < 0.0, "%s %s" % [from_right["position"], from_left["position"]])
	_check("the short way round, across the wrap at pi", SnakeLogic.steer_byte(3.0, Vector2.from_angle(-3.0)) == 1 and SnakeLogic.steer_byte(-3.1, Vector2.from_angle(3.1)) == 0xFF)
	_check("exactly the opposite direction is turned to the right, from any heading", SnakeLogic.steer_byte(0.0, Vector2(-1, 0)) == 1 and SnakeLogic.steer_byte(PI / 2.0, Vector2(0, -1)) == 1 and SnakeLogic.steer_byte(-PI / 2.0, Vector2(0, 1)) == 1)
	_check("a head that is close enough to the direction goes straight", SnakeLogic.steer_byte(0.0, Vector2.from_angle(0.05)) == 0 and SnakeLogic.steer_byte(0.0, Vector2.from_angle(-0.05)) == 0 and SnakeLogic.steer_byte(0.0, Vector2.from_angle(0.08)) == 1 and SnakeLogic.steer_byte(0.0, Vector2.from_angle(-0.08)) == 0xFF and SnakeLogic.steer_byte(0.3, Vector2.ZERO) == 0)
	_check("the pointer gives the direction from the head, and nothing when it is on the head", SnakeLogic.mouse_direction(Vector2(10, 10), Vector2(13, 14)) == Vector2(3, 4) and SnakeLogic.mouse_direction(Vector2(10, 10), Vector2(10.1, 10.1)) == Vector2.ZERO)


func _check_prediction() -> void:
	var start := {"position": Vector3(10.0, 0.0, -5.0), "heading": 0.0}
	var straight := SnakeLogic.predict(start, PackedByteArray([0]), 1.0 / SnakeLogic.TICK_RATE)
	var step := SnakeLogic.SPEED / SnakeLogic.TICK_RATE
	_check("straight step goes along the heading", _near(straight["position"].x, 10.0 + step) and _near(straight["position"].z, -5.0) and _near(straight["heading"], 0.0), str(straight))
	var turn_step := SnakeLogic.TURN_RATE / SnakeLogic.TICK_RATE
	var left := SnakeLogic.predict(start, PackedByteArray([0xFF]), 1.0 / SnakeLogic.TICK_RATE)
	var right := SnakeLogic.predict(start, PackedByteArray([1, 1, 65]), 1.0 / SnakeLogic.TICK_RATE)
	_check("turns change the heading by the turn rate", _near(left["heading"], -turn_step) and _near(right["heading"], turn_step), "%s and %s" % [left["heading"], right["heading"]])
	# The head turns first and then walks, as the server does: after one step to the left it has walked along the new heading.
	var turned_first := absf(left["position"].x - (10.0 + cos(-turn_step) * step)) < 1e-6 and absf(left["position"].z - (-5.0 + sin(-turn_step) * step)) < 1e-6
	_check("the head turns before it walks", turned_first, str(left["position"]))
	var near_pi := SnakeLogic.predict({"position": Vector3.ZERO, "heading": PI - 0.01}, PackedByteArray([1]), 1.0 / SnakeLogic.TICK_RATE)
	_check("heading wraps near pi", near_pi["heading"] < 0.0 and near_pi["heading"] > -PI - 1e-4, str(near_pi["heading"]))
	var same := SnakeLogic.predict(start, PackedByteArray(), 1.0 / SnakeLogic.TICK_RATE)
	_check("empty input leaves the state", same == start)
	var state := start
	for i in 30:
		state = SnakeLogic.predict(state, PackedByteArray([0]), 1.0 / SnakeLogic.TICK_RATE)
	_check("thirty straight steps walk one second", _near(state["position"].x, 10.0 + SnakeLogic.SPEED, 1e-3), str(state["position"]))
	# 64 steps of a turn that adds up to a whole circle bring the head back where it began.
	var circle := start
	var dt := TAU / (SnakeLogic.TURN_RATE * 64.0)
	for i in 64:
		circle = SnakeLogic.predict(circle, PackedByteArray([1]), dt)
	_check("a full circle comes back", _near(circle["position"].x, 10.0, 1e-3) and _near(circle["position"].z, -5.0, 1e-3) and _near(wrapf(circle["heading"], -PI, PI), 0.0, 1e-3), str(circle))


func _check_names() -> void:
	var known := {"A": 1, "Renan": 678332370, "a_b": 118747, "Player1": 3758629960080, "0123456789": 1134330681655262645, "zzzzzzzzzz": 951617749834222900, "__________": 1152921504606846975}
	var all_match := true
	var round_trip := true
	for text in known:
		if SnakeLogic.encode_name(text) != known[text]:
			all_match = false
		if SnakeLogic.decode_name(known[text]) != text:
			round_trip = false
	_check("names encode to the numbers the server uses", all_match)
	_check("those numbers decode to the names", round_trip)
	var refused := SnakeLogic.encode_name("") == -1 and SnakeLogic.encode_name("abcdefghijk") == -1 and SnakeLogic.encode_name("a b") == -1 and SnakeLogic.encode_name("a-b") == -1 and SnakeLogic.encode_name("é") == -1
	_check("wrong names are refused", refused)
	var every := "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_"
	var lengths_ok := true
	for length in range(1, 11):
		var text := ""
		for i in length:
			text += every[(i * 7 + length) % every.length()]
		lengths_ok = lengths_ok and SnakeLogic.decode_name(SnakeLogic.encode_name(text)) == text
	_check("names of every length come back", lengths_ok and SnakeLogic.decode_name(0) == "")
	_check("a blip without a name is Player N", SnakeLogic.display_name(0, 0) == "Player 1" and SnakeLogic.display_name(41, 0) == "Player 42" and SnakeLogic.display_name(6, 0) == "Player 7" and SnakeLogic.display_name(6, SnakeLogic.encode_name("Ana")) == "Ana")
	var phrase := "Use 1 to 10 letters, digits or _"
	_check("the name screen explains what is wrong", SnakeLogic.name_error("Ana") == "" and SnakeLogic.name_error("") == phrase and SnakeLogic.name_error("a b") == phrase and SnakeLogic.name_error("12345678901") == phrase)
	var with_name := SnakeLogic.name_input(0xFF, "Ana")
	_check("the input carries the turn, the kind and the name", with_name == PackedByteArray([0xFF, 1, 65, 110, 97]) and SnakeLogic.name_input(0, "") == PackedByteArray([0]) and SnakeLogic.name_input(1, "abcdefghij").size() <= 16)


func _check_screen_numbers() -> void:
	var colors := {}
	for owner in 5:
		colors[SnakeLogic.owner_color(owner)] = true
	_check("five colors for the snakes", colors.size() == 5 and SnakeLogic.owner_color(5) == SnakeLogic.owner_color(0))
	_check("the length of a snake follows its score", SnakeLogic.length_for_score(0) == 2 and SnakeLogic.length_for_score(3) == 3 and SnakeLogic.length_for_score(381) == 129 and SnakeLogic.length_for_score(65535) == 129)
	var zoom_ok := _near(SnakeLogic.zoom_for(Vector2(1152, 648)), 1152.0 / 46.0)
	for size in [Vector2(1152, 648), Vector2(1920, 1080), Vector2(3440, 1440), Vector2(400, 900)]:
		var zoom := SnakeLogic.zoom_for(size)
		zoom_ok = zoom_ok and size.x / zoom <= SnakeLogic.VIEW_WIDTH + 1e-3 and size.y / zoom <= SnakeLogic.VIEW_HEIGHT + 1e-3
	_check("the window never shows more than the server sends", zoom_ok)
	var blips := []
	for i in 14:
		blips.append({"owner": i, "score": (i % 5) * 10, "name": 0})
	blips[3]["name"] = SnakeLogic.encode_name("Ana")
	var rows := SnakeLogic.leaderboard_rows(blips)
	var order_ok := rows.size() == 10
	for i in range(1, rows.size()):
		var before: Dictionary = rows[i - 1]
		var row: Dictionary = rows[i]
		order_ok = order_ok and (before["score"] > row["score"] or (before["score"] == row["score"] and before["owner"] < row["owner"]))
	_check("the leaderboard is sorted, ties by owner, and cut at ten", order_ok and rows[0]["place"] == 1 and rows[9]["place"] == 10, str(rows))
	var text_ok := false
	for row in rows:
		if row["owner"] == 3:
			text_ok = row["text"] == "Ana"
	_check("the leaderboard shows the names", text_ok and rows[0]["text"] == "Player %d" % (rows[0]["owner"] + 1))
	var panel := Vector2(180, 180)
	_check("the minimap puts the world in the panel", SnakeLogic.minimap_point(Vector2(-200, -200), panel) == Vector2(0, 0) and SnakeLogic.minimap_point(Vector2(200, 200), panel) == panel and SnakeLogic.minimap_point(Vector2(0, 0), panel) == panel / 2.0)


func _check_growth() -> void:
	# The scale of the radius at some scores: the numbers that come from the square root of the share of the way to the
	# full score, worked out by hand (0.5 m at 0 points, 2 m at 1024 or more).
	var expected := {0: 1.0, 3: 1.16238, 60: 1.72618, 150: 2.14820, 381: 2.82993, 1024: 4.0, 65535: 4.0}
	var scale_ok := true
	var shown := ""
	for score in expected:
		var got := SnakeLogic.radius_scale(score)
		scale_ok = scale_ok and _near(got, expected[score], 1e-4)
		shown += " %d:%.4f" % [score, got]
	_check("the radius grows with the square root of the score", scale_ok, shown)
	_check("the radii are 0.5 m for a new snake and 2 m for a big one", _near(SnakeLogic.segment_radius(0), 0.5) and _near(SnakeLogic.segment_radius(1024), 2.0) and _near(SnakeLogic.head_visual_radius(1024), 2.6), "%s %s %s" % [SnakeLogic.segment_radius(0), SnakeLogic.segment_radius(1024), SnakeLogic.head_visual_radius(1024)])
	var never_shrinks := true
	var before := SnakeLogic.radius_scale(0)
	for score in range(1, 2049):
		var now := SnakeLogic.radius_scale(score)
		never_shrinks = never_shrinks and now >= before and now <= SnakeLogic.MAX_RADIUS_SCALE + 1e-6
		before = now
	_check("the radius never shrinks and never passes the maximum", never_shrinks and SnakeLogic.MAX_RADIUS_SCALE > 1.0)
	_check("a new snake sees the window and a big one sees the largest", _near(SnakeLogic.view_scale(0), 1.0) and _near(SnakeLogic.view_scale(1024), SnakeLogic.MAX_VIEW_SCALE) and SnakeLogic.MAX_VIEW_SCALE > 0.0, "%s %s" % [SnakeLogic.view_scale(0), SnakeLogic.view_scale(1024)])
	var size := Vector2(1152, 648)
	var wider := SnakeLogic.zoom_for(size, 1.5)
	var shows_ok := _near(SnakeLogic.zoom_for(size, 1.0), 1152.0 / 46.0) and _near(wider, SnakeLogic.zoom_for(size) / 1.5)
	for scale_factor in [1.0, 1.25, 1.5]:
		for window in [Vector2(1152, 648), Vector2(1920, 1080), Vector2(3440, 1440), Vector2(400, 900)]:
			var zoom := SnakeLogic.zoom_for(window, scale_factor)
			shows_ok = shows_ok and window.x / zoom <= SnakeLogic.VIEW_WIDTH * scale_factor + 1e-3 and window.y / zoom <= SnakeLogic.VIEW_HEIGHT * scale_factor + 1e-3
	_check("the window never shows more than the server sends, at any view scale", shows_ok, str(wider))
	var rising := SnakeLogic.ease_view_scale(1.0, 1.5, 0.1)
	var falling := SnakeLogic.ease_view_scale(1.5, 1.0, 0.01)
	var arriving := SnakeLogic.ease_view_scale(1.45, 1.5, 0.1)
	_check("the view widens by about one a second and narrows at once", _near(rising, 1.1, 1e-3) and _near(falling, 1.0) and _near(arriving, 1.5), "%s %s %s" % [rising, falling, arriving])
	# A view that is larger than one (the game starts with 1, so these give the scale that the rules would): none for a new
	# snake, the whole of it for a big one, and in between as much as the radius has grown.
	var halfway := (SnakeLogic.radius_scale(150) - 1.0) / (SnakeLogic.MAX_RADIUS_SCALE - 1.0)
	_check("a view of 1.5 grows with the snake from 1 to 1.5", _near(SnakeLogic.view_scale(0, 1.5), 1.0) and _near(SnakeLogic.view_scale(1024, 1.5), 1.5) and _near(SnakeLogic.view_scale(150, 1.5), 1.0 + 0.5 * halfway) and SnakeLogic.view_scale(60, 1.5) > 1.0, "%s %s %s" % [SnakeLogic.view_scale(0, 1.5), SnakeLogic.view_scale(1024, 1.5), SnakeLogic.view_scale(150, 1.5)])
	# The camera on its way up, a frame at a time: it widens by about one a second, does not pass what the view says, and the
	# window it shows is never larger than the server covers for that view.
	var current := 1.0
	var steps := 0
	var camera_ok := true
	while current < 1.5 - 1e-9 and steps < 100:
		var before_zoom := SnakeLogic.zoom_for(size, current)
		current = SnakeLogic.ease_view_scale(current, 1.5, 1.0 / SnakeLogic.TICK_RATE)
		camera_ok = camera_ok and current <= 1.5 + 1e-9 and SnakeLogic.zoom_for(size, current) < before_zoom and size.x / SnakeLogic.zoom_for(size, current) <= SnakeLogic.VIEW_WIDTH * current + 1e-3
		steps += 1
	_check("the camera widens frame by frame to the view of the snake and stops there", camera_ok and _near(current, 1.5) and steps >= 14 and steps <= 17, "%s after %d frames" % [current, steps])
	var plain := SnakeLogic.food_style(1, 0, 5)
	_check("a piece of ordinary food looks as it always did", _near(plain["radius"], 0.29) and plain["color"] == SnakeLogic.owner_color(0) and _near(plain["glow_scale"], 2.2) and _near(plain["glow_alpha"], 0.2), str(plain))
	var dropped := SnakeLogic.food_style(1, 3, 5)
	_check("a piece that a dead snake left is bigger, brighter and in the color of that snake", dropped["radius"] > plain["radius"] and dropped["glow_scale"] > plain["glow_scale"] and dropped["glow_alpha"] > plain["glow_alpha"] and dropped["color"] == SnakeLogic.owner_color(2), str(dropped))
	_check("a piece that stands out is 1.7 times as wide as the ordinary one of the same value", _near(SnakeLogic.food_style(16, 3, 5)["radius"], 1.7 * SnakeLogic.food_style(16, 0, 5)["radius"]), "%s against %s" % [SnakeLogic.food_style(16, 3, 5)["radius"], SnakeLogic.food_style(16, 0, 5)["radius"]])
	_check("the label of your name floats higher over a wider head", _near(SnakeLogic.balloon_height(1.0), 2.2) and SnakeLogic.balloon_height(2.0) > SnakeLogic.balloon_height(1.0) and _near(SnakeLogic.name_height(1.0), 1.3) and SnakeLogic.name_height(2.0) > SnakeLogic.name_height(1.0))


func _check_name_file() -> void:
	var path := "user://snake_check.cfg"
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
	var absent := SnakeLogic.load_name(path) == ""
	var saved := SnakeLogic.save_name(path, "Ana_7") == OK and SnakeLogic.load_name(path) == "Ana_7"
	var refused := SnakeLogic.save_name(path, "bad name!") != OK and SnakeLogic.load_name(path) == "Ana_7"
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
	_check("the name is remembered in a file", absent and saved and refused, "%s %s %s" % [absent, saved, refused])


func _check_reconnection() -> void:
	_check("the waits between tries grow and stop growing", _near(SnakeLogic.reconnect_delay(1, 0.5), 0.5) and _near(SnakeLogic.reconnect_delay(3, 0.5), 2.0) and _near(SnakeLogic.reconnect_delay(30, 0.5), 5.0) and SnakeLogic.parse_port("0") == -1 and SnakeLogic.parse_port("7777") == 7777)
	_check("a dropped connection is tried again unless it was left on purpose", SnakeLogic.wants_reconnect(TesseraClient.State.DISCONNECTED, false) and not SnakeLogic.wants_reconnect(TesseraClient.State.DISCONNECTED, true) and not SnakeLogic.wants_reconnect(TesseraClient.State.REJECTED, false) and SnakeLogic.reconnect_text(3.0, 2) == "reconnecting in 3 s (attempt 2)" and SnakeLogic.retry_is_due(1000, 1500) and not SnakeLogic.retry_is_due(-1, 1500) and SnakeLogic.retry_deadline(100, 1.5) == 1600 and _near(SnakeLogic.retry_seconds_left(1600, 100), 1.5))


# The same table as the test of the server (Game::AckOf), with the sequence number on the left.
const ACK_TABLE := [[0, 0], [1, 1], [2, 2], [255, 255], [256, 1], [257, 2], [510, 255], [511, 1], [4294967295, 255]]


func _check_ping() -> void:
	var table_ok := true
	for pair in ACK_TABLE:
		table_ok = table_ok and SnakeLogic.ack_of(pair[0]) == pair[1]
	var never_zero := true
	for sequence in range(1, 100001):
		never_zero = never_zero and SnakeLogic.ack_of(sequence) != 0
	_check("ack_of gives the table of the server and never 0 for an input", table_ok and never_zero)
	# One round trip: inputs 1, 2 and 3 go out at 0, 33 and 66 ms, and the head says 1 at 50 ms.
	var ping := PingTracker.new()
	ping.sent(1, 0)
	ping.sent(2, 33)
	ping.sent(3, 66)
	var first := ping.acked(1, 50)
	_check("an ack gives the round trip of its input", first == 50 and ping.count() == 1 and _near(ping.average_ms(), 50.0) and ping.worst_ms() == 50, "%d, %d samples, %s, worst %d" % [first, ping.count(), ping.average_ms(), ping.worst_ms()])
	# The ack of 3 at 120 ms: 54 ms, and 2 goes away with no sample and no loss.
	var second := ping.acked(3, 120)
	_check("a later ack measures its own input and drops the older ones without counting them lost", second == 54 and ping.count() == 2 and _near(ping.average_ms(), 52.0) and ping.worst_ms() == 54 and ping.pending_count() == 0 and ping.lost == 0, "%d, %d samples, %s, worst %d, %d pending, %d lost" % [second, ping.count(), ping.average_ms(), ping.worst_ms(), ping.pending_count(), ping.lost])
	_check("the same ack read again measures nothing", ping.acked(3, 130) == -1 and ping.count() == 2)
	_check("an ack that is 0 or matches no input measures nothing", ping.acked(9, 140) == -1 and ping.acked(0, 140) == -1 and ping.count() == 2)
	# Lost: input 4 goes out at 200 ms and waits.
	ping.sent(4, 200)
	ping.expire(2100)
	ping.expire(2200)
	var kept: bool = ping.lost == 0 and ping.pending_count() == 1
	ping.expire(2201)
	_check("an input that waits for more than 2 s is given up as lost, and not before", kept and ping.lost == 1 and ping.pending_count() == 0, "%d lost, %d pending" % [ping.lost, ping.pending_count()])
	# The numbers go round: 256 has the ack of 1, and the newest input with an ack is the one that is measured.
	var round_trip := PingTracker.new()
	round_trip.sent(1, 0)
	round_trip.sent(256, 10)
	var wrapped := round_trip.acked(1, 60)
	_check("when the numbers go round the newest input with that ack is the one measured", wrapped == 50 and round_trip.pending_count() == 0, "%d, %d pending" % [wrapped, round_trip.pending_count()])
	# The window: one slow sample, then 130 of 40 ms. The slow one is out of the 120 that count.
	var window := PingTracker.new()
	window.sent(1, 0)
	window.acked(1, 900)
	for sequence in range(2, 132):
		window.sent(sequence, sequence * 100)
		window.acked(SnakeLogic.ack_of(sequence), sequence * 100 + 40)
	_check("the average and the worst value are made from the last 120 round trips", window.count() == 120 and window.worst_ms() == 40 and _near(window.average_ms(), 40.0), "%d samples, worst %d, average %s" % [window.count(), window.worst_ms(), window.average_ms()])
	# An input below 1 is refused.
	var refused := PingTracker.new()
	refused.sent(0, 5)
	refused.sent(-3, 5)
	# The ack that was read last is not measured again, even when an input with the same ack is still waiting
	# (the numbers go round: 256 has the ack of 1).
	var again := PingTracker.new()
	again.sent(1, 0)
	_check("the first ack is measured", again.acked(1, 40) == 40)
	for sequence in range(2, 257):
		again.sent(sequence, 100)
	_check("the same ack read again measures nothing even when an input with that ack waits", again.acked(1, 200) == -1 and again.count() == 1)
	# The oldest input goes when more than 300 wait, and the newest stay: 301 inputs at their own number in ms.
	var evicting := PingTracker.new()
	for sequence in range(1, 302):
		evicting.sent(sequence, sequence)
	_check("when more than 300 wait the oldest goes and the newest is measured", evicting.acked(SnakeLogic.ack_of(301), 400) == 99 and evicting.pending_count() == 0, "%d" % evicting.acked(SnakeLogic.ack_of(301), 400))
	_check("an input number below 1 is not kept", refused.pending_count() == 0 and refused.acked(1, 10) == -1 and refused.acked(0, 10) == -1)
	# clear_pending keeps what was measured and the lost; reset keeps nothing, and the ack that was the last measures again.
	var kept_track := PingTracker.new()
	kept_track.sent(1, 0)
	kept_track.acked(1, 30)
	kept_track.sent(2, 100)
	kept_track.expire(3000)
	kept_track.sent(3, 3100)
	kept_track.clear_pending()
	_check("clearing what waits keeps the samples and the lost", kept_track.pending_count() == 0 and kept_track.count() == 1 and kept_track.lost == 1 and kept_track.acked(3, 3200) == -1)
	kept_track.reset()
	kept_track.sent(1, 0)
	_check("a reset forgets everything, the last ack included", kept_track.count() == 0 and _near(kept_track.average_ms(), -1.0) and kept_track.worst_ms() == -1 and kept_track.lost == 0 and kept_track.acked(1, 20) == 20)
	# At most 300 inputs wait.
	var many := PingTracker.new()
	for sequence in range(1, 302):
		many.sent(sequence, 0)
	_check("at most 300 inputs wait for their answer, the oldest goes", many.pending_count() == 300, "%d" % many.pending_count())


func _check_stats_line() -> void:
	var fields := {"state": "alive", "heads": 3, "segments": 40, "food": 12, "blips": 3, "own_head": 17, "name": "Ana", "fps": 60, "ping": {"samples": 120, "avg": 48.3, "worst": 95, "lost": 2}, "smoothing": {"stalls": 4, "gap_holds": 9, "resyncs": 1, "lag_ticks": 2.1}, "prediction": {"state": "active", "last_error": 0.012, "reconciliations": 3600, "snaps": 0}, "playout": {"target": 3, "shown": 3.4, "extrapolating": 0.0, "stalls": 1, "rewinds": 0}}
	var expected := "stats: alive, heads 3, segments 40, food 12, blips 3, own head 17, name Ana, fps 60 | ping avg 48 ms, worst 95 ms, lost 2 (120 samples) | smoothing stalls 4, gap_holds 9, resyncs 1, lag 2.1 ticks | prediction active, last_error 0.012, reconciliations 3600, snaps 0 | heads delay target 3 ticks, shown 3.4 ticks, extrapolating 0.0, stalls 1, rewinds 0"
	var line := SnakeLogic.stats_line(fields)
	_check("the line of statistics has the counts, the ping, the smoothing, the prediction and the heads", line == expected, line)
	# An average of 48.6 rounds up, it is not cut.
	fields["ping"]["avg"] = 48.6
	_check("the average of the ping is rounded, not cut", SnakeLogic.stats_line(fields).contains("ping avg 49 ms,"), SnakeLogic.stats_line(fields))
	fields["ping"] = {"samples": 0, "avg": -1.0, "worst": -1, "lost": 0}
	_check("with no samples the ping group says so", SnakeLogic.stats_line(fields).contains(" | ping -- ms (no samples yet) | smoothing "), SnakeLogic.stats_line(fields))
	var empty := SnakeLogic.stats_line({})
	_check("an empty dictionary gives a line of zeros, not an error", empty.begins_with("stats: ") and empty.contains("heads 0, segments 0, food 0, blips 0, own head -1") and empty.contains("ping -- ms (no samples yet)") and empty.contains("stalls 0, gap_holds 0, resyncs 0, lag 0.0 ticks") and empty.contains("reconciliations 0, snaps 0") and empty.contains("heads delay target 0 ticks, shown 0.0 ticks, extrapolating 0.0, stalls 0, rewinds 0"), empty)
	_check("the line has four separators and one row", line.count(" | ") == 4 and not line.contains("\n") and empty.count(" | ") == 4 and not empty.contains("\n"))


func _check_ping_in_main() -> void:
	# main.gd is not in the tree here, so nothing connects: the times are given, no clock is read.
	var main := (load("res://main.tscn") as PackedScene).instantiate()
	var tracker = main.get("ping")
	var wired: bool = tracker is PingTracker and main.has_method("note_input_sent") and main.has_method("note_ack")
	_check("main keeps a tracker of the round trips and can be told when an input went out and which ack was read", wired)
	if wired:
		var line: String = main.stats_text()
		_check("the statistics of a client that has not connected say there are no samples, and show the smoothing and the prediction", line.contains("ping -- ms (no samples yet)") and line.contains("smoothing stalls") and line.contains("prediction "), line)
		main.note_input_sent(5, 1000)
		main.note_ack(SnakeLogic.ack_of(5), 1050)
		_check("an input that went out at 1000 ms and was acked at 1050 ms is a round trip of 50 ms", main.ping.count() == 1 and _near(main.ping.average_ms(), 50.0), "%d samples, average %s" % [main.ping.count(), main.ping.average_ms()])
		_check("the statistics show the round trip", main.stats_text().contains("ping avg 50 ms, worst 50 ms, lost 0 (1 sample)"), main.stats_text())
		main._forget_entities()
		_check("a lost connection forgets the round trips", main.ping.count() == 0)
	main.free()


func _check_blip_without_a_name() -> void:
	# The blip of your snake can be gone, or have no value yet, while the screen asks for the line: the property is
	# null then, and neither the line nor the check of the name may fail. No blip with this id exists here.
	var main := (load("res://main.tscn") as PackedScene).instantiate()
	main.own_blip = 123456
	var line: String = main.stats_text()
	_check("the line of statistics does not fail when the blip of the player has no name", line.begins_with("stats: ") and line.contains("name ,"), line)
	_check("the name of the player is not confirmed while the blip has none", not main.name_is_confirmed())
	main.free()


func _check_interpolation_delay() -> void:
	# The others are shown 4 ticks (about 133 ms) in the past, so that a pause or jitter of the network of up to about
	# 100 ms does not leave the smoothing without a state to move towards.
	var main := (load("res://main.tscn") as PackedScene).instantiate()
	_check("the other snakes are shown 4 ticks in the past", main.INTERPOLATION_DELAY_TICKS == 4, str(main.INTERPOLATION_DELAY_TICKS))
	main.free()


func _check_scene() -> void:
	var scene := load("res://main.tscn") as PackedScene
	var main := scene.instantiate() if scene != null else null
	_check("the main scene loads and builds", scene != null and main != null and main.get_script() != null)
	if main != null:
		main.free()


func _check_scores_in_main() -> void:
	# How wide a snake is drawn comes from its score: your own from your head, the others from their blips, nothing from a
	# snake that is not known. main.gd is not in the tree here, so nothing connects.
	var main := (load("res://main.tscn") as PackedScene).instantiate()
	main.own_owner = 7
	main.last_score = 60
	main.blip_scores = {3: 1024, 9: 12}
	_check("a snake is as wide as its own score: yours from your head, the others from their blips, none from nothing", main.score_of(7) == 60 and main.score_of(3) == 1024 and main.score_of(9) == 12 and main.score_of(4) == 0, "%s %s %s %s" % [main.score_of(7), main.score_of(3), main.score_of(9), main.score_of(4)])
	# The camera is as far away as the view of the snake says.
	var window := Vector2(1152, 648)
	main.own_view_scale = 1.0
	var close_zoom: float = main.zoom_for_window(window)
	main.own_view_scale = 1.5
	_check("the camera moves away as the view of the snake widens", _near(close_zoom, 1152.0 / 46.0) and _near(main.zoom_for_window(window), close_zoom / 1.5), "%s then %s" % [close_zoom, main.zoom_for_window(window)])
	main.free()


# A stand-in for main.gd with what the screens read from it.
func _fake_main(own_owner: int, entries: Array, score := 42, head := -1) -> Node:
	var script := GDScript.new()
	script.source_code = """extends Node
var state := 2
var last_score := %d
var own_owner := %d
var own_head := %d
var last_position := Vector2.ZERO
var player_name_text := 'Ana'
var connection_line := ''
var show_stats := false
var entries := []
var stats := ''
func blip_entries() -> Array:
	return entries
func view_rect() -> Rect2:
	return Rect2(-23, -13, 46, 26)
func stats_text() -> String:
	return stats
""" % [score, own_owner, head]
	script.reload()
	var node := Node.new()
	node.set_script(script)
	node.entries = entries
	return node


func _entry(owner: int, score: int, text: String, where: Vector2) -> Dictionary:
	return {"owner": owner, "score": score, "name": maxi(SnakeLogic.encode_name(text), 0), "position": where}


func _check_screens() -> void:
	# The leaderboard: three snakes, and the player is the one with the owner 7.
	var hud := CanvasLayer.new()
	hud.set_script(load("res://hud.gd"))
	root.add_child(hud)
	await process_frame
	var fake := _fake_main(7, [_entry(3, 10, "", Vector2.ZERO), _entry(7, 50, "Zed", Vector2(10, 10)), _entry(9, 30, "", Vector2(-50, 20))])
	hud.update_from(fake)
	var built: bool = hud.rows.size() == SnakeLogic.LEADERBOARD_LINES
	_check("the leaderboard has ten lines and marks the line of the player", built and hud.highlighted_rows() == [0] and hud.row_names[0].text == "Zed" and hud.row_names[1].text == "Player 10", str(hud.highlighted_rows()))
	# The statistics are shown one group to a line, and only when they are asked for.
	fake.stats = "a | b | c"
	hud.update_from(fake)
	var hidden: bool = hud.stats_label.text == ""
	fake.show_stats = true
	hud.update_from(fake)
	_check("the statistics on the screen have one group on each line, and show only when asked", hidden and hud.stats_label.text == "a\nb\nc", hud.stats_label.text)
	fake.show_stats = false
	# The minimap: five snakes give five dots.
	var minimap := Control.new()
	minimap.set_script(load("res://minimap.gd"))
	var five := _fake_main(2, [_entry(1, 0, "", Vector2(-190, -190)), _entry(2, 0, "", Vector2(0, 0)), _entry(3, 0, "", Vector2(190, 190)), _entry(4, 0, "", Vector2(5, -80)), _entry(5, 0, "", Vector2(100, 100))])
	minimap.main = five
	root.add_child(minimap)
	await process_frame
	await process_frame
	await process_frame
	_check("the minimap draws a dot for every snake", minimap.point_count() == 5, str(minimap.point_count()))
	# The screen of the name.
	var menu := CanvasLayer.new()
	menu.set_script(load("res://menu.gd"))
	root.add_child(menu)
	var submitted := []
	menu.submitted.connect(func(text: String) -> void: submitted.append(text))
	menu.open("")
	menu.set_name_text("bad name!")
	var refused: bool = not menu.button_enabled() and menu.error_text() != ""
	menu.set_name_text("Ana")
	var accepted: bool = menu.button_enabled() and menu.error_text() == ""
	menu.line_edit.text_submitted.emit("Ana")
	_check("the name screen refuses a bad name and gives a good one once", refused and accepted and submitted == ["Ana"], "%s %s %s" % [refused, accepted, submitted])
	for node in [hud, minimap, menu, fake, five]:
		node.free()


# The arena is drawn with the radius that the score of each snake gives, and a piece that a dead snake left stands out.
func _check_arena_drawing() -> void:
	# The label of your name floats higher over a wider head: in a window with no camera a meter is a pixel.
	var hud := CanvasLayer.new()
	hud.set_script(load("res://hud.gd"))
	root.add_child(hud)
	await process_frame
	var thin := _fake_main(7, [], 0, 1)
	hud.update_from(thin)
	await process_frame
	var y_thin: float = hud.balloon.position.y
	var wide := _fake_main(7, [], 1024, 1)
	hud.update_from(wide)
	await process_frame
	var y_wide: float = hud.balloon.position.y
	var rise := SnakeLogic.balloon_height(SnakeLogic.radius_scale(1024)) - SnakeLogic.balloon_height(1.0)
	_check("the hud puts the label of your name higher over a wider head", hud.balloon.visible and _near(y_thin - y_wide, rise, 0.5), "%s against %s, expected %s higher" % [y_thin, y_wide, rise])
	for node in [hud, thin, wide]:
		node.free()
	# The collection of what is drawn, with a stand-in for main.gd that knows a few entities.
	var script := GDScript.new()
	script.source_code = """extends Node
var entities := {}
var props := {}
var scores := {}
var blips := {}
var own_owner := 7
var own_head := -1
var client := self
func get_property(id: int, property: String) -> Variant:
	return props.get(id, {}).get(property, null)
func score_of(owner_id: int) -> int:
	return scores.get(owner_id, 0)
func shown_position(id: int) -> Variant:
	return props[id]["position"]
func shown_heading(_id: int) -> Variant:
	return 0.0
func view_rect() -> Rect2:
	return Rect2(-50, -50, 100, 100)
func own_body_points() -> PackedVector2Array:
	return PackedVector2Array()
"""
	script.reload()
	var fake := Node.new()
	fake.set_script(script)
	fake.scores = {3: 1024, 4: 0}
	fake.entities = {1: {"kind": SnakeLogic.KIND_SEGMENT, "owner": 3}, 2: {"kind": SnakeLogic.KIND_SEGMENT, "owner": 4}, 3: {"kind": SnakeLogic.KIND_HEAD, "owner": 3}, 5: {"kind": SnakeLogic.KIND_FOOD, "owner": -1}, 6: {"kind": SnakeLogic.KIND_FOOD, "owner": -1}}
	fake.props = {1: {"position": Vector2(0, 0)}, 2: {"position": Vector2(5, 0)}, 3: {"position": Vector2(10, 0)}, 5: {"position": Vector2(0, 5), "value": 1, "dropped_by": 3}, 6: {"position": Vector2(0, 8), "value": 1, "dropped_by": 0}}
	var view := Node2D.new()
	view.set_script(load("res://world_view.gd"))
	view.main = fake
	view._collect()
	var radii_ok: bool = view.segment_radii.size() == 2 and _near(view.segment_radii[0], 2.0) and _near(view.segment_radii[1], 0.5) and view.head_radii.size() == 1 and _near(view.head_radii[0], 2.6)
	var food_ok: bool = view.food_colors.size() == 2 and view.food_colors[0] == SnakeLogic.owner_color(2) and view.food_radii[0] > view.food_radii[1] and view.food_glow_alphas[0] > view.food_glow_alphas[1] and view.food_colors[1] == SnakeLogic.owner_color(6 % 5)
	_check("the arena draws a snake as wide as its score, and a piece that a dead snake left in the color of that snake", radii_ok and food_ok, "%s %s %s %s" % [view.segment_radii, view.head_radii, view.food_radii, view.food_colors])
	view.free()
	fake.free()


# The points of a body laid by a trail, as a short text for the messages of a failed check.
func _points_text(points: PackedVector2Array, count := 6) -> String:
	var text := ""
	for i in mini(points.size(), count):
		text += " (%.3f, %.3f)" % [points[i].x, points[i].y]
	return text


func _same_points(a: PackedVector2Array, b: Array, tolerance := 1e-3) -> bool:
	if a.size() != b.size():
		return false
	for i in a.size():
		if a[i].distance_to(b[i]) > tolerance:
			return false
	return true


# A copy of World::LayBodyAlongTrail written the plain way, with the trail as the server keeps it: the head first.
func _naive_lay(trail: Array, count: int, spacing: float) -> Array:
	var result := []
	var walked := 0.0
	var next := 0
	for v in range(1, trail.size()):
		var from: Vector2 = trail[v - 1]
		var to: Vector2 = trail[v]
		var length := from.distance_to(to)
		while next < count and walked + length >= float(next + 1) * spacing:
			var along := float(next + 1) * spacing - walked
			var t := along / length if length > 0.0 else 0.0
			result.append(from + (to - from) * t)
			next += 1
		walked += length
	while next < count:
		result.append(trail.back())
		next += 1
	return result


func _check_body_trail() -> void:
	# 1. A new snake lies straight behind its head.
	var fresh := BodyTrail.new()
	fresh.reset(Vector2(10, 5), 0.0)
	_check("a new trail is a straight line behind the head", _same_points(fresh.lay(3, 1.0), [Vector2(9, 5), Vector2(8, 5), Vector2(7, 5)]), _points_text(fresh.lay(3, 1.0)))
	# 2. A head that walks in a straight line drags its body behind it.
	var straight := BodyTrail.new()
	straight.reset(Vector2(0, 0), 0.0)
	for x in range(1, 6):
		straight.push(Vector2(x, 0))
	_check("the segments are spaced along a straight walk", _same_points(straight.lay(2, 1.0), [Vector2(4, 0), Vector2(3, 0)]), _points_text(straight.lay(2, 1.0)))
	# 3. Around a corner the distance is the one along the path, not the straight one: (0,0) to (3,0) to (3,4).
	var corner := BodyTrail.new()
	corner.reset(Vector2(0, 0), 0.0)
	for point in [Vector2(1, 0), Vector2(2, 0), Vector2(3, 0), Vector2(3, 1), Vector2(3, 2), Vector2(3, 3), Vector2(3, 4)]:
		corner.push(point)
	var around := corner.lay(6, 1.0)
	_check("around a corner the distance is measured along the path", _same_points(around, [Vector2(3, 3), Vector2(3, 2), Vector2(3, 1), Vector2(3, 0), Vector2(2, 0), Vector2(1, 0)]), _points_text(around))
	# 4. A step that is smaller than MIN_STEP does not make a new point, but the head that is shown now is where the body starts from.
	var small := BodyTrail.new()
	small.reset(Vector2(0, 0), 0.0)
	var before := small.point_count()
	for k in range(1, 5):
		small.push(Vector2(0.01 * k, 0))
	var from_head := small.lay(1, 1.0)
	_check("small steps add no point, and the body starts from the head as it is", small.point_count() == before and from_head.size() == 1 and from_head[0].distance_to(Vector2(-0.96, 0)) < 1e-4, "%d points (was %d), %s" % [small.point_count(), before, _points_text(from_head)])
	# 5. A trail that is shorter than the body leaves the rest of it at the end of the trail.
	var short := BodyTrail.new()
	short.reset(Vector2(10, 5), 0.0)
	var long_body := short.lay(200, 1.0)
	_check("what does not fit stays at the end of the trail", long_body.size() == 200 and long_body[127].distance_to(Vector2(-118, 5)) < 1e-3 and long_body[128].distance_to(Vector2(-119, 5)) < 1e-3 and long_body[199].distance_to(Vector2(-119, 5)) < 1e-3, _points_text(long_body.slice(125, 131)))
	# 6. No segments, no points.
	_check("a body of no segments is empty", short.lay(0, 1.0).is_empty())
	# 7. A very long walk keeps a bounded trail that still reaches the last segment.
	var walked := BodyTrail.new()
	walked.reset(Vector2(0, 0), 0.0)
	for i in range(1, 100001):
		walked.push(Vector2(i * 0.1, 0))
	var far := walked.lay(129, 1.0)
	_check("a very long walk keeps at most MAX_POINTS and still reaches 128 and 129 m behind the head", walked.point_count() <= BodyTrail.MAX_POINTS and far.size() == 129 and absf(far[127].x - (10000.0 - 128.0)) < 0.01 and absf(far[128].x - (10000.0 - 129.0)) < 0.01, "%d points, %s" % [walked.point_count(), _points_text(far.slice(126, 129))])
	# 8. The same curve, at two frame rates, gives the same body: a circle of 2 m, 10 s at 6 m/s.
	var slow := _walk_circle(1.0 / 30.0)
	var fast := _walk_circle(1.0 / 144.0)
	var worst := 0.0
	var a := slow.lay(20, 1.0)
	var b := fast.lay(20, 1.0)
	for i in 20:
		worst = maxf(worst, a[i].distance_to(b[i])) if a.size() == 20 and b.size() == 20 else 99.0
	_check("the same curve walked at 30 and at 144 frames a second gives the same body", worst < 0.02, "worst %s m" % worst)
	# 9. The same as the rule of the server, on a path with curves.
	var trail := BodyTrail.new()
	trail.reset(Vector2(3, 4), 0.5)
	var naive := [Vector2(3, 4), Vector2(3, 4) - Vector2.from_angle(0.5) * BodyTrail.REACH]
	var at := Vector2(3, 4)
	var heading := 0.5
	for i in 500:
		heading += 0.12 * sin(i * 0.05) + 0.03
		at += Vector2.from_angle(heading) * 0.2
		trail.push(at)
		naive.push_front(at)
	var expected := _naive_lay(naive, 128, 1.0)
	_check("the body is the one that LayBodyAlongTrail makes from the same path", _same_points(trail.lay(128, 1.0), expected), _points_text(trail.lay(128, 1.0), 3) + " against" + _points_text(PackedVector2Array(expected), 3))
	# 10. Reset and clear empty it, and a trail that is reset starts again from a new head.
	var emptied := BodyTrail.new()
	emptied.reset(Vector2(1, 1), 0.0)
	emptied.push(Vector2(2, 1))
	var had := emptied.point_count() > 0 and emptied.length() > 0.0
	emptied.reset(Vector2(5, 5), 0.0)
	var again := emptied.point_count() == 2 and _near(emptied.length(), BodyTrail.REACH) and _same_points(emptied.lay(1, 1.0), [Vector2(4, 5)])
	walked.reset(Vector2(1, 1), 0.0)
	again = again and walked.point_count() == 2 and _near(walked.length(), BodyTrail.REACH) and _same_points(walked.lay(2, 1.0), [Vector2(0, 1), Vector2(-1, 1)])
	emptied.clear()
	var is_empty := emptied.point_count() == 0 and emptied.length() == 0.0 and emptied.lay(3, 1.0).is_empty()
	emptied.reset(Vector2(7, 7), 0.0)
	_check("a reset starts the trail again, from a new head, and clear empties it", had and again and is_empty and emptied.point_count() == 2 and _near(emptied.length(), BodyTrail.REACH) and _same_points(emptied.lay(1, 1.0), [Vector2(6, 7)]))
	# 11. The numbers.
	_check("the spacing is the one of the rules and the trail reaches 129 of them", SnakeLogic.SPACING == 1.0 and _near(BodyTrail.REACH, 129.0))


# A head that goes round a circle of 2 meters at 6 m/s for ten seconds, a frame every dt seconds.
func _walk_circle(dt: float) -> BodyTrail:
	var trail := BodyTrail.new()
	trail.reset(Vector2(2, 0), PI / 2.0)
	var steps := roundi(10.0 / dt)
	for i in range(1, steps + 1):
		var angle := 3.0 * dt * i
		trail.push(Vector2(2.0 * cos(angle), 2.0 * sin(angle)))
	return trail


func _check_correction() -> void:
	# tau 0.15 s, snap 2 m.
	var fade := Correction.new(0.15, 2.0)
	fade.add(Vector2(1, 0))
	_check("a correction is a displacement that is added", fade.value() == Vector2(1, 0), str(fade.value()))
	fade.step(0.15)
	_check("after one time constant it has fallen to 1 over e", _near(fade.value().x, exp(-1.0), 1e-5) and fade.value().y == 0.0, str(fade.value()))
	# Half a second in steps of three different sizes comes to the same: exp(-3.3333) = 0.035674.
	var results := []
	for pair in [[30, 1.0 / 60.0], [5, 0.1], [1, 0.5]]:
		var run := Correction.new(0.15, 2.0)
		run.add(Vector2(1, 0))
		for i in pair[0]:
			run.step(pair[1])
		results.append(run.value().x)
	_check("the fade does not depend on the frame rate", _near(results[0], exp(-0.5 / 0.15), 1e-6) and _near(results[0], results[1], 1e-6) and _near(results[1], results[2], 1e-6), str(results))
	var twice := Correction.new(0.15, 2.0)
	twice.add(Vector2(0.5, 0))
	twice.add(Vector2(0.5, 0))
	_check("two corrections add up", twice.value() == Vector2(1, 0), str(twice.value()))
	# Over the limit it does not slide: it is dropped and the caller is told, and exactly at the limit it still slides.
	var limit := Correction.new(0.15, 2.0)
	var small := limit.add(Vector2(1.5, 0))
	var big := limit.add(Vector2(0.6, 0))
	var at_limit := Correction.new(0.15, 2.0)
	var exact := at_limit.add(Vector2(2.0, 0))
	_check("a correction that is too big is dropped and says so, and one of exactly the limit is kept", small and not big and limit.value() == Vector2.ZERO and exact and at_limit.value() == Vector2(2, 0), "%s %s %s %s" % [small, big, limit.value(), exact])
	var tiny := Correction.new(0.15, 2.0)
	tiny.add(Vector2(0.002, 0))
	tiny.step(0.15)
	_check("a displacement under a millimeter is exactly zero", tiny.value() == Vector2.ZERO, str(tiny.value()))
	var odd := Correction.new(0.15, 2.0)
	odd.add(Vector2(1, 0))
	for dt in [0.0, -1.0, INF, NAN]:
		odd.step(dt)
	_check("a time step that is zero, negative or not a number changes nothing", odd.value() == Vector2(1, 0), str(odd.value()))
	odd.clear()
	_check("clear drops the displacement", odd.value() == Vector2.ZERO)
	var turning := Correction.new(0.15, 20.0)
	turning.add(Vector2(3, 4))
	turning.step(0.2)
	var kept := turning.value()
	_check("a displacement fades in a straight line, it does not turn", _near(kept.length(), 5.0 * exp(-0.2 / 0.15), 1e-4) and _near(kept.x / kept.length(), 0.6, 1e-5) and _near(kept.y / kept.length(), 0.8, 1e-5), str(kept))


# A state of a head as the server sends it: the position in steps of 0.05 m and the heading in 10 bits.
func _as_sent(state: Dictionary) -> Dictionary:
	var position: Vector3 = state["position"]
	return {"position": Vector2(snappedf(position.x, 0.05), snappedf(position.z, 0.05)), "heading": snappedf(state["heading"], TAU / 1024.0)}


# The head after `ticks` ticks of the rule of the server, turning by `turn` (-1, 0 or 1) in every one.
func _walk_head(state: Dictionary, turn: int, ticks: int) -> Dictionary:
	var input := PackedByteArray([turn & 0xFF])
	for i in ticks:
		state = SnakeLogic.predict(state, input, 1.0 / SnakeLogic.TICK_RATE)
	return state


func _check_ticks_between() -> void:
	var wrong := ""
	var cases := 0
	for start_heading in [0.3, 3.1, -2.0]:
		var start := {"position": Vector3(10.013, 0.0, -5.021), "heading": start_heading}
		for turn in [0, 1, -1]:
			for n in range(1, 17):
				var end := _walk_head(start, turn, n)
				var a := _as_sent(start)
				var b := _as_sent(end)
				var got := SnakeLogic.ticks_between(a["position"], a["heading"], b["position"], b["heading"])
				cases += 1
				if got != n and wrong == "":
					wrong = "heading %s, turn %d, %d ticks gave %d" % [start_heading, turn, n, got]
	_check("the ticks between two states come from the length of the path, for 1 to 16 ticks straight, left and right, across the wrap at pi", wrong == "" and cases == 144, wrong)
	var here := {"position": Vector3(0, 0, 0), "heading": 0.0}
	var ten_meters := SnakeLogic.ticks_between(Vector2.ZERO, 0.0, Vector2(10, 0), 0.0)
	var seventeen := _as_sent(_walk_head(here, 0, 17))
	var far := SnakeLogic.ticks_between(Vector2.ZERO, 0.0, seventeen["position"], seventeen["heading"])
	_check("states that are more than 16 ticks apart are not connected", ten_meters == -1 and far == -1, "%d %d" % [ten_meters, far])
	# One tick away but turned by a whole radian, or five meters away: not a head that moved by the rule.
	var turned := SnakeLogic.ticks_between(Vector2.ZERO, 0.0, Vector2(0.2, 0), 1.0)
	var five := SnakeLogic.ticks_between(Vector2.ZERO, 0.0, Vector2(5, 0), 0.0)
	_check("states that the rule cannot connect are not connected", turned == -1 and five == -1, "%d %d" % [turned, five])


func _head_state(tick: int, position: Vector2, heading: float) -> Array:
	return [tick, position, heading]


# The states of a head at consecutive ticks, from the rule of the server.
func _head_states(first_tick: int, start: Dictionary, turn: int, count: int) -> Array:
	var result := []
	var state := start
	for i in count:
		var position: Vector3 = state["position"]
		result.append([first_tick + i, Vector2(position.x, position.z), state["heading"]])
		state = _walk_head(state, turn, 1)
	return result


func _fill(track: HeadTrack, states: Array) -> void:
	for entry in states:
		track.add(entry[0], entry[1], entry[2])


func _check_head_track() -> void:
	var origin := {"position": Vector3(1.0, 0.0, 1.0), "heading": 0.0}
	# 5. Between two states it is the point between them, and at a state it is the state.
	var straight := HeadTrack.new()
	_fill(straight, _head_states(10, origin, 0, 3))
	var middle: Dictionary = straight.sample(10.5, 9.0)
	var at_state: Dictionary = straight.sample(11.0, 9.0)
	_check("between two states in a straight line the head is half way, and at a state it is there", middle["position"].distance_to(Vector2(1.1, 1.0)) < 1e-6 and at_state["position"].distance_to(Vector2(1.2, 1.0)) < 1e-6 and middle["extrapolated"] == 0.0 and not middle["held"], "%s %s" % [middle, at_state])
	# 6. Before the first state it is the first one.
	var early: Dictionary = straight.sample(3.0, 9.0)
	_check("before the first state the head is at the first state", early["position"].distance_to(Vector2(1.0, 1.0)) < 1e-6 and early["extrapolated"] == 0.0, str(early))
	# 7. A curve with only the two ends known: the blend follows it, and a straight line between the ends does not.
	var curve := _head_states(10, origin, 1, 7)
	var bent := HeadTrack.new()
	bent.add(10, curve[0][1], curve[0][2])
	bent.add(16, curve[6][1], curve[6][2])
	var shown: Dictionary = bent.sample(13.0, 9.0)
	var real: Vector2 = curve[3][1]
	var by_line: Vector2 = (curve[0][1] as Vector2).lerp(curve[6][1], 0.5)
	_check("a blend of two states six ticks apart follows the curve between them to within a centimeter", shown["position"].distance_to(real) < 0.01, "%s m off" % shown["position"].distance_to(real))
	_check("the heading of that blend is the heading that the head had at that tick", absf(wrapf(shown["heading"] - float(curve[3][2]), -PI, PI)) < 0.01, "%s against %s" % [shown["heading"], curve[3][2]])
	_check("a straight line between the same two states would be more than 5 cm off, so the blend has to follow the heading", by_line.distance_to(real) > 0.05, "%s m off" % by_line.distance_to(real))
	# 8. Past the last state it goes on by the rule of the server, with the turn that the last two states show.
	var turning := _head_states(19, {"position": Vector3(2.0, 0.0, 3.0), "heading": 0.2}, 1, 2)
	var extra := HeadTrack.new()
	_fill(extra, turning)
	var predicted := _walk_head({"position": Vector3(turning[1][1].x, 0.0, turning[1][1].y), "heading": turning[1][2]}, 1, 3)
	var three: Dictionary = extra.sample(23.0, 9.0)
	var half_way: Dictionary = extra.sample(22.5, 9.0)
	var two := _walk_head({"position": Vector3(turning[1][1].x, 0.0, turning[1][1].y), "heading": turning[1][2]}, 1, 2)
	var two_at := Vector2(two["position"].x, two["position"].z)
	var three_at := Vector2(predicted["position"].x, predicted["position"].z)
	_check("past the last state the head goes on as the rule of the server does", three["position"].distance_to(three_at) < 1e-5 and _near(three["heading"], predicted["heading"], 1e-5) and _near(three["extrapolated"], 3.0) and not three["held"], "%s against %s" % [three, predicted])
	_check("half a tick past a tick is between that tick and the next", half_way["position"].distance_to(two_at.lerp(three_at, 0.5)) < 1e-5 and half_way["extrapolated"] == 2.5, "%s" % [half_way])
	# 9. The limit: past it the head waits where it got to.
	var limited: Dictionary = extra.sample(20.0 + 30.0, 9.0)
	var at_limit: Dictionary = extra.sample(20.0 + 9.0, 9.0)
	_check("past the limit of the extrapolation the head holds where the limit put it", limited["position"] == at_limit["position"] and limited["held"] and limited["extrapolated"] == 9.0 and not extra.sample(25.0, 9.0)["held"], "%s %s" % [limited, at_limit])
	# 10. A limit of zero is the old behavior: the head waits at the last state.
	var held: Dictionary = extra.sample(24.0, 0.0)
	_check("with a limit of zero the head waits at the last state", held["position"] == turning[1][1] and held["held"] and held["extrapolated"] == 0.0, str(held))
	# 11. States that are not connected are not blended: the older one waits until the tick of the newer.
	var apart := HeadTrack.new()
	apart.add(10, Vector2(0, 0), 0.0)
	apart.add(30, Vector2(4, 0), 0.0)
	var jumped := HeadTrack.new()
	jumped.add(10, Vector2(0, 0), 0.0)
	jumped.add(11, Vector2(10, 0), 0.0)
	_check("states that are not connected are not blended: the older waits and the newer comes at its tick", apart.sample(20.0, 9.0)["position"] == Vector2(0, 0) and apart.sample(29.9, 9.0)["position"] == Vector2(0, 0) and apart.sample(30.0, 9.0)["position"] == Vector2(4, 0) and jumped.sample(10.5, 9.0)["position"] == Vector2(0, 0) and jumped.sample(11.0, 9.0)["position"] == Vector2(10, 0), "%s" % [jumped.sample(10.5, 9.0)])
	# The turn is not estimated across states that are not connected.
	var no_turn: Dictionary = apart.sample(33.0, 9.0)
	_check("past a state that was not connected to the one before, the head goes straight", no_turn["heading"] == 0.0 and no_turn["position"].distance_to(Vector2(4.6, 0)) < 1e-6, str(no_turn))
	# 12. A state at a tick that is not newer is ignored, and no more than 16 are kept.
	var many := HeadTrack.new()
	many.add(5, Vector2(0, 0), 0.0)
	many.add(5, Vector2(9, 9), 0.0)
	many.add(4, Vector2(9, 9), 0.0)
	var ignored: bool = many.count() == 1 and many.sample(5.0, 9.0)["position"] == Vector2(0, 0)
	for k in range(1, 20):
		many.add(5 + k, Vector2(0.2 * k, 0), 0.0)
	_check("a state that is not newer is ignored and only the 16 newest are kept", ignored and many.count() == 16 and many.latest_tick() == 24 and many.sample(0.0, 9.0)["position"].distance_to(Vector2(0.2 * 4, 0)) < 1e-6, "%d kept, latest %d, %s" % [many.count(), many.latest_tick(), many.sample(0.0, 9.0)])
	# 13. Nothing known, nothing shown; and clear forgets.
	var nothing := HeadTrack.new()
	var forgot := HeadTrack.new()
	forgot.add(1, Vector2.ZERO, 0.0)
	forgot.clear()
	_check("a head with no states shows nothing", nothing.sample(5.0, 9.0).is_empty() and forgot.sample(1.0, 9.0).is_empty() and nothing.latest_tick() == -1 and forgot.count() == 0)
	# 14. The turn that goes on past the last state is at most the turn of the rule, however much the two last states say.
	var quick := HeadTrack.new()
	quick.add(18, Vector2(0, 0), 0.0)
	quick.add(20, Vector2(0.4, 0), 0.249)
	var spun: Dictionary = quick.sample(23.0, 9.0)
	_check("the turn that goes on is limited to the turn of the rule", _near(spun["heading"], 0.249 + 3.0 * SnakeLogic.TURN_RATE / SnakeLogic.TICK_RATE, 1e-6), str(spun))
	# The cost, printed and not checked, so that a slow machine does not fail it: 128 heads with a full history.
	var memory_before := Performance.get_monitor(Performance.MEMORY_STATIC)
	var tracks := []
	var states := _head_states(100, origin, 1, 16)
	for k in 128:
		var t := HeadTrack.new()
		_fill(t, states)
		tracks.append(t)
	var started := Time.get_ticks_usec()
	for t in tracks:
		t.sample(110.5, 9.0)
	var spent := Time.get_ticks_usec() - started
	print("COST 128 heads with 16 states: sample %d us for all, static memory %d bytes more" % [spent, Performance.get_monitor(Performance.MEMORY_STATIC) - memory_before])


# A small random number generator with a fixed seed (the one of the C library), so that the streams below are the same on
# every machine. Returns a number from 0 to 1 and keeps its state in the dictionary.
func _lcg(state: Dictionary) -> float:
	state["s"] = (int(state["s"]) * 1103515245 + 12345) & 0x7fffffff
	return float(state["s"]) / 2147483648.0


const TICK_MS := 1000.0 / 30.0


# The arrivals of a stream of states, one for each tick, `extra_ms` late each (a function of the tick), delivered in order:
# an array of [time in ms, tick].
func _stream(first_tick: int, count: int, extra_ms: Callable) -> Array:
	var arrivals := []
	var last := 0.0
	for k in count:
		var tick := first_tick + k
		var at := maxf(last, float(k) * TICK_MS + float(extra_ms.call(k)))
		last = at
		arrivals.append([roundi(at), tick])
	return arrivals


func _check_delay_tuner() -> void:
	# 1. A regular stream: the shortest delay.
	var calm := DelayTuner.new()
	var always_min := true
	for arrival in _stream(0, 150, func(_k: int) -> float: return 0.0):
		calm.arrived(arrival[0], arrival[1], 1)
		always_min = always_min and calm.target_delay_ticks() == DelayTuner.MIN_DELAY_TICKS
	_check("a regular stream keeps the delay at its smallest", always_min and DelayTuner.MIN_DELAY_TICKS == 2 and DelayTuner.MAX_DELAY_TICKS == 8, str(calm.target_delay_ticks()))
	# 2. A stream that is late by 0 to 200 ms: the delay is never under how much later than the fastest arrival of the last 10 s
	# an arrival is (worked out here the plain way), once 2 s have gone by.
	var noisy := DelayTuner.new()
	var rng := {"s": 12345}
	var covered := true
	var worst_short := 0.0
	var window := []  # [arrival time, time that it took] of the last 10 s
	var arrivals := _stream(0, 900, func(_k: int) -> float:
		return 200.0 * _lcg(rng))
	for k in arrivals.size():
		var arrival: Array = arrivals[k]
		noisy.arrived(arrival[0], arrival[1], 1)
		var took: float = float(arrival[0]) - float(arrival[1]) * TICK_MS
		window.append([arrival[0], took])
		while window[0][0] < arrival[0] - 10000:
			window.pop_front()
		if arrival[0] > 2000:
			var fastest := 1e12
			for entry in window:
				fastest = minf(fastest, entry[1])
			var lateness := took - fastest
			worst_short = maxf(worst_short, lateness - float(noisy.target_delay_ticks()) * TICK_MS)
			covered = covered and float(noisy.target_delay_ticks()) * TICK_MS >= lateness
	_check("with a lateness of up to 200 ms the delay ends between 5 and 8 and is never under the lateness of the arrival", covered and noisy.target_delay_ticks() >= 5 and noisy.target_delay_ticks() <= 8, "%d, %s ms short" % [noisy.target_delay_ticks(), worst_short])
	# 3. A pause of 300 ms and then the nine ticks at once: the delay goes up to the top at that arrival.
	var paused := DelayTuner.new()
	for arrival in _stream(0, 91, func(_k: int) -> float: return 0.0):
		paused.arrived(arrival[0], arrival[1], 1)
	var before_burst := paused.target_delay_ticks()
	paused.arrived(3300, 99, 9)
	_check("a pause of 300 ms makes the delay go up at once, on the arrival of the nine ticks", before_burst == 2 and paused.target_delay_ticks() == 8, "%d then %d" % [before_burst, paused.target_delay_ticks()])
	# 4. And it comes down slowly: still the top at 1.9 s, one tick a second after the 2 s of waiting, back to 2 after 7 s.
	var seen := {}
	var lowest := 8
	for k in range(100, 100 + 40 * 8):
		var at := roundi(float(k) * TICK_MS) + 0
		paused.arrived(at, k, 1)
		var since := (at - 3300) / 1000.0
		lowest = mini(lowest, paused.target_delay_ticks())
		for probe in [1.9, 2.1, 3.1, 4.1, 5.1, 6.1, 7.1]:
			if since >= probe and not seen.has(probe):
				seen[probe] = paused.target_delay_ticks()
	_check("the delay stays at the top for 2 s, then comes down one tick a second to the smallest and no further", seen.get(1.9) == 8 and seen.get(2.1) == 7 and seen.get(3.1) == 6 and seen.get(4.1) == 5 and seen.get(5.1) == 4 and seen.get(6.1) == 3 and seen.get(7.1) == 2 and lowest == 2, str(seen))
	# 5. The network gets 90 ms slower for good (90 and the margin of 20 ms are 110 ms, which is four ticks): the delay goes up, and later, when the old fast arrivals have left the 10 s
	# that the base is taken from, it comes back down.
	var slower := DelayTuner.new()
	var at_10 := -1
	var at_18 := -1
	var after_rise := -1
	for arrival in _stream(0, 20 * 30, func(k: int) -> float: return 0.0 if k < 150 else 90.0):
		slower.arrived(arrival[0], arrival[1], 1)
		if arrival[0] >= 5500 and after_rise < 0:
			after_rise = slower.target_delay_ticks()
		if arrival[0] >= 10000 and at_10 < 0:
			at_10 = slower.target_delay_ticks()
		if arrival[0] >= 18000 and at_18 < 0:
			at_18 = slower.target_delay_ticks()
	_check("a slower network raises the delay, and it comes back once the base has moved on", after_rise == 4 and at_10 == 4 and at_18 == 2, "%d, %d, %d" % [after_rise, at_10, at_18])
	# 6. The oldest tick of a burst is the one that waited longest: six ticks at once after a pause of 200 ms.
	var oldest := DelayTuner.new()
	var newest_only := DelayTuner.new()
	for arrival in _stream(0, 91, func(_k: int) -> float: return 0.0):
		oldest.arrived(arrival[0], arrival[1], 1)
		newest_only.arrived(arrival[0], arrival[1], 1)
	oldest.arrived(3200, 96, 6)
	newest_only.arrived(3200, 96, 1)
	_check("the tick that waited longest in a burst is the one that counts", oldest.target_delay_ticks() == 6 and newest_only.target_delay_ticks() == 2, "%d against %d" % [oldest.target_delay_ticks(), newest_only.target_delay_ticks()])
	# 7. Never outside 2 to 8, even when the lateness is up to two seconds.
	var wild := DelayTuner.new()
	var wild_rng := {"s": 99}
	var inside := true
	for arrival in _stream(0, 1500, func(_k: int) -> float: return 2000.0 * _lcg(wild_rng)):
		wild.arrived(arrival[0], arrival[1], 1)
		inside = inside and wild.target_delay_ticks() >= 2 and wild.target_delay_ticks() <= 8
	_check("the delay stays from 2 to 8 ticks, whatever the lateness", inside)


# Runs a play-out clock in frames of 1/60 s: before each frame the arrivals that are due (an array of [seconds, tick]), then
# the frame. `observe` is called after each frame with the time, the clock and a dictionary of the caller (a function that is
# made here keeps its own copy of the plain variables around it, so what it finds goes in the dictionary).
func _drive_playout(playout: Playout, arrivals: Array, seconds: float, observe: Callable, found: Dictionary) -> void:
	var next := 0
	for frame in roundi(seconds * 60.0):
		var at := float(frame) / 60.0
		while next < arrivals.size() and arrivals[next][0] <= at + 1e-9:
			playout.on_arrival(arrivals[next][1])
			next += 1
		playout.advance(1.0 / 60.0)
		observe.call(at, playout, found)


# One state a tick (every 1/30 s) from tick `first`, for `count` ticks, the first one at `start` seconds.
func _regular(first: int, count: int, start: float) -> Array:
	var arrivals := []
	for k in count:
		arrivals.append([start + float(k) / 30.0, first + k])
	return arrivals


# A break in the timeline: what was learnt about the time that the states take is forgotten, and the delay that was wanted stays.
func _check_delay_tuner_restart() -> void:
	var tuner := DelayTuner.new()
	for arrival in _stream(0, 150, func(_k: int) -> float: return 0.0):
		tuner.arrived(arrival[0], arrival[1], 1)
	tuner.arrived(5000 + 100, 150, 1)  # a late state: the delay goes up
	var raised := tuner.target_delay_ticks()
	tuner.restart()
	_check("a restart keeps the delay that was wanted", tuner.target_delay_ticks() == raised and raised > DelayTuner.MIN_DELAY_TICKS, "%d then %d" % [raised, tuner.target_delay_ticks()])
	# The ticks go on from a number that is 3.5 s too low for the clock: with the old floor that is a lateness of 3.5 s.
	var after := 0
	for k in 90:
		tuner.arrived(7000 + k * 33, 100 + k, 1)
		after = maxi(after, tuner.target_delay_ticks())
	_check("after a restart a regular stream does not raise the delay", after <= raised and tuner.target_delay_ticks() < raised + 1 and tuner.lateness_ms() < 50.0, "%d, %s ms" % [after, tuner.lateness_ms()])


func _check_playout() -> void:
	# 8. The first state: the clock starts the delay and half a tick behind it.
	var first := Playout.new()
	first.set_delay(2.0)
	first.on_arrival(100)
	_check("the clock starts the delay and three quarters of a tick behind the first state", _near(first.display_tick(), 97.25) and _near(first.lag_ticks(), 2.75) and first.extrapolating_ticks() == 0.0, str(first.display_tick()))
	# 9. A regular stream: the clock stays about the delay behind the newest state.
	var steady := Playout.new()
	steady.set_delay(2.0)
	var lags := {"low": 99.0, "high": -99.0}
	_drive_playout(steady, _regular(100, 150, 0.0), 5.0, func(at: float, p: Playout, found: Dictionary) -> void:
		if at > 0.1:
			found["low"] = minf(found["low"], p.lag_ticks())
			found["high"] = maxf(found["high"], p.lag_ticks()), lags)
	_check("in a regular stream the clock is about the delay behind the newest state, within half a tick, and never has to wait", lags["low"] >= 1.4 and lags["high"] <= 2.6 and steady.stalls == 0 and steady.rewinds == 0 and steady.resyncs == 0, "from %s to %s, %d stalls, %d rewinds, %d resyncs" % [lags["low"], lags["high"], steady.stalls, steady.rewinds, steady.resyncs])
	# 10. The states stop at tick 100: the clock goes past it, as far as the limit and no further, and that is one stall.
	var silent := Playout.new()
	silent.set_delay(2.0)
	var quiet := {"passed": false, "most": 0.0}
	_drive_playout(silent, [[0.0, 100]], 3.0, func(_at: float, p: Playout, found: Dictionary) -> void:
		found["passed"] = found["passed"] or p.display_tick() > 100.0
		found["most"] = maxf(found["most"], p.extrapolating_ticks()), quiet)
	_check("with no states the clock goes past the newest one up to the limit of 9 ticks and stops there, counting one stall", quiet["passed"] and _near(quiet["most"], 9.0) and _near(silent.extrapolating_ticks(), 9.0) and silent.stalls == 1, "%s, %d stalls" % [quiet, silent.stalls])
	# 11. A pause of the network: the states stop for 0.4 s and then all that the server did comes at once. The clock never goes
	# back, and never jumps by more than a tick.
	var burst := _regular(100, 31, 0.0)
	burst.append_array(_regular(142, 60, 1.3))
	var network := Playout.new()
	network.set_delay(2.0)
	var after_network := {"previous": -1.0, "smooth": true, "biggest": 0.0, "final_lag": 0.0}
	_drive_playout(network, burst, 3.0, func(at: float, p: Playout, found: Dictionary) -> void:
		if found["previous"] >= 0.0:
			found["smooth"] = found["smooth"] and p.display_tick() >= found["previous"]
			found["biggest"] = maxf(found["biggest"], p.display_tick() - found["previous"])
		found["previous"] = p.display_tick()
		if at > 2.9:
			found["final_lag"] = p.lag_ticks(), after_network)
	_check("after a pause of the network the clock never goes back, never jumps by a tick, and comes back to the delay", after_network["smooth"] and after_network["biggest"] <= 1.0 and after_network["final_lag"] >= 1.4 and after_network["final_lag"] <= 2.6 and network.rewinds == 0 and network.resyncs == 0, "%s, %d rewinds, %d resyncs" % [after_network, network.rewinds, network.resyncs])
	# 12. A pause of the server: the states stop for 0.5 s and then only the next one comes (the server does not run the ticks
	# that it missed). The clock has gone past the newest state, and has to come back.
	var server_pause := _regular(100, 31, 0.0)
	server_pause.append_array(_regular(131, 60, 1.5))
	var stopped := Playout.new()
	stopped.set_delay(2.0)
	var around := {"before": 0.0, "after": 0.0}
	_drive_playout(stopped, server_pause, 3.0, func(at: float, p: Playout, found: Dictionary) -> void:
		if at > 1.45 and at < 1.47:
			found["before"] = p.display_tick()
		if at >= 1.5 and found["after"] == 0.0:
			found["after"] = p.display_tick(), around)
	_check("after a pause of the server the clock, which went past the newest state, comes back to the delay", stopped.rewinds == 1 and around["before"] > 135.0 and around["after"] < 131.0 and around["after"] >= 128.5, "%d rewinds, %s" % [stopped.rewinds, around])
	# 13. A new delay of 5: the clock slows down to it a little, it does not stop and does not jump.
	var changing := Playout.new()
	changing.set_delay(2.0)
	var slowing := {"last": -1.0, "back": true, "stops": true, "jumps": true, "changed": false, "lag": 0.0}
	_drive_playout(changing, _regular(100, 300, 0.0), 8.0, func(at: float, p: Playout, found: Dictionary) -> void:
		if at >= 2.0 and not found["changed"]:
			found["changed"] = true
			p.set_delay(5.0)
		elif found["last"] >= 0.0:
			var step: float = p.display_tick() - found["last"]
			found["back"] = found["back"] and step >= 0.0
			found["stops"] = found["stops"] and step >= 0.89 * 0.5 - 1e-9
			found["jumps"] = found["jumps"] and step <= 1.11 * 0.5 + 1e-9
		found["last"] = p.display_tick()
		if at > 7.9:
			found["lag"] = p.lag_ticks(), slowing)
	_check("a longer delay is reached by running a little slower, with no pause and no jump", slowing["back"] and slowing["stops"] and slowing["jumps"] and slowing["lag"] >= 4.4 and slowing["lag"] <= 5.6 and changing.rewinds == 0 and changing.resyncs == 0, "%s, %d rewinds, %d resyncs" % [slowing, changing.rewinds, changing.resyncs])
	# 14. Far behind its target: it goes to it and counts a resync (the run stops at the frame of the arrival).
	var behind := Playout.new()
	behind.set_delay(2.0)
	_drive_playout(behind, [[0.0, 100], [0.5, 140]], 0.52, func(_at: float, _p: Playout, _found: Dictionary) -> void: pass, {})
	_check("a clock that is more than 4 ticks behind its target goes to it and counts a resync", behind.resyncs == 1 and behind.lag_ticks() >= 1.9 and behind.lag_ticks() <= 2.6, "%d resyncs, lag %s" % [behind.resyncs, behind.lag_ticks()])


func _check_own_body_in_main() -> void:
	# main.gd is not in the tree here, so nothing connects and the head that is shown is given to it.
	var main := (load("res://main.tscn") as PackedScene).instantiate()
	var wired: bool = "own_trail" in main and main.get("own_trail") is BodyTrail and main.has_method("own_segment_count") and main.has_method("own_body_points") and main.has_method("note_own_head_shown")
	_check("main keeps the path of your head and can lay the body of your snake along it", wired)
	if wired:
		# The count comes from the score, as the rules count it (1 + score / 3, up to 128), and not from the segments that the
		# server shows: it shows your own segments only near the head, so a long snake that turns back would lose its tail.
		main.own_owner = 7
		main.last_score = 6
		_check("the segments of your snake are counted from its score", main.own_segment_count() == 3, str(main.own_segment_count()))
		main.last_score = 30
		_check("a snake with fewer segments in view than its score gives is still drawn whole", main.own_segment_count() == 11, str(main.own_segment_count()))
		main.last_score = 100000
		_check("the body of your snake is never longer than the rules allow", main.own_segment_count() == SnakeLogic.MAX_SEGMENTS, str(main.own_segment_count()))
		main.last_score = 6
		main.own_head = -1
		main.note_own_head_shown(Vector2(10, 5), 0.0)
		_check("there is no body to draw without a head", main.own_body_points().is_empty())
		main.own_head = 5
		for k in range(1, 11):
			main.note_own_head_shown(Vector2(10.0 + 0.2 * k, 5), 0.0)
		var body: PackedVector2Array = main.own_body_points()
		_check("the body of your snake is laid from the head that is shown, one segment every SPACING of its path", body.size() == 3 and body[0].distance_to(Vector2(11.0, 5)) < 1e-3 and body[1].distance_to(Vector2(10.0, 5)) < 1e-3 and body[2].distance_to(Vector2(9.0, 5)) < 1e-3, str(body))
		for k in range(1, 11):
			main.note_own_head_shown(Vector2(12.0, 5.0 + 0.2 * k), 0.0)
		body = main.own_body_points()
		_check("the body of your snake follows a turn of the path and is not laid straight behind the head again", body.size() == 3 and body[0].distance_to(Vector2(12.0, 6.0)) < 1e-3 and body[1].distance_to(Vector2(12.0, 5.0)) < 1e-3 and body[2].distance_to(Vector2(11.0, 5.0)) < 1e-3, str(body))
		main.forget_own_body()
		_check("the path is forgotten with the head", main.own_trail.point_count() == 0 and main.own_body_points().is_empty())
	main.free()


# The numbers that the prediction of your head is corrected with are the ones of this game, and the extension accepts them.
func _check_correction_settings() -> void:
	var main := (load("res://main.tscn") as PackedScene).instantiate()
	var wired: bool = main.has_method("apply_correction_settings") and "OWN_CORRECTION_SECONDS" in main and "OWN_SNAP_DISTANCE" in main
	_check("main has the time and the distance of the correction of your head, and sets them", wired)
	if wired:
		var seconds: float = main.get("OWN_CORRECTION_SECONDS")
		var distance: float = main.get("OWN_SNAP_DISTANCE")
		_check("the time of the correction and the distance are in the limits that the extension accepts", seconds >= 0.0 and seconds <= 5.0 and distance > 0.0, "%s s, %s m" % [seconds, distance])
		main.apply_correction_settings()
		_check("the extension has the time of the correction of this game", is_equal_approx(main.client.smoothing_seconds, seconds), str(main.client.smoothing_seconds))
		_check("the extension has the distance from which the head jumps", is_equal_approx(main.client.snap_distance, distance), str(main.client.snap_distance))
		_check("the extension did not refuse them", main.client.get_last_error() == "", main.client.get_last_error())
	main.free()


# main.gd with an own head (id 1) and the head of another snake (id 2, owner 3), outside the tree, fed with simulated states.
func _heads_main() -> Node:
	var main := (load("res://main.tscn") as PackedScene).instantiate()
	main.own_owner = 7
	main.own_head = 1
	main.entities = {1: {"kind": SnakeLogic.KIND_HEAD, "owner": 7}, 2: {"kind": SnakeLogic.KIND_HEAD, "owner": 3}}
	return main


# One frame of 1/60 s: the heads that the server has just sent (a state of each, or none), and then the frame.
func _head_frame(main: Node, now_ms: int, states: Dictionary, framework := Vector2.INF, dt := 1.0 / 60.0) -> void:
	for id in states:
		var state: Dictionary = states[id]
		var position: Vector3 = state["position"]
		main.observe_head(id, Vector2(position.x, position.z), state["heading"], framework)
	main.settle_heads(now_ms, dt)


func _check_heads_in_main() -> void:
	var probe := (load("res://main.tscn") as PackedScene).instantiate()
	var wired: bool = "heads" in probe and "playout" in probe and "tuner" in probe and "body_shift" in probe and probe.has_method("observe_head") and probe.has_method("settle_heads")
	_check("main keeps the heads, the clock they are shown by and the delay tuner", wired)
	probe.free()
	if not wired:
		return
	# 1. A regular stream, one state a tick (every second frame of 1/60 s): the other head, which goes round in a circle, walks at 6 m/s and is not far
	# behind its last state.
	var main := _heads_main()
	var own := {"position": Vector3(0, 0, 0), "heading": 0.0}
	var other := {"position": Vector3(20, 0, 20), "heading": 0.5}
	var now := 1000
	var last_state := Vector2.ZERO
	var positions := []
	var farthest := 0.0
	for frame in 90:
		var states := {}
		if frame % 2 == 0:
			own = _walk_head(own, 0, 1)
			other = _walk_head(other, 1, 1)
			states = {1: own, 2: other}
			last_state = Vector2(other["position"].x, other["position"].z)
		_head_frame(main, now + roundi(frame * 1000.0 / 60.0), states)
		var shown = main.shown_position(2)
		if frame >= 40:
			positions.append(shown)
			farthest = maxf(farthest, shown.distance_to(last_state))
	var walked := 0.0
	for k in range(1, positions.size()):
		walked += (positions[k] as Vector2).distance_to(positions[k - 1])
	var speed: float = walked / (float(positions.size() - 1) / 60.0)
	_check("in a regular stream the other head moves at about 6 m/s and is not far from its last state", speed > 5.0 and speed < 7.0 and farthest < 1.0, "%s m/s, %s m from the last state" % [speed, farthest])
	main.free()
	# 1b. A head that was left out of some ticks (it comes every second tick, and says 2 ticks went by) does not make the clock
	# go faster than the heads that come every tick: the ticks that go by are the least of what the heads say.
	main = _heads_main()
	main.entities[4] = {"kind": SnakeLogic.KIND_HEAD, "owner": 5}
	var always_own := {"position": Vector3(0, 0, 0), "heading": 0.0}
	var always := {"position": Vector3(20, 0, 20), "heading": 0.5}
	var skipping := {"position": Vector3(-20, 0, 20), "heading": 2.0}
	for tick in range(1, 31):
		always_own = _walk_head(always_own, 0, 1)
		always = _walk_head(always, 1, 1)
		var tick_states := {1: always_own, 2: always}
		if tick % 2 == 0:
			skipping = _walk_head(skipping, 1, 2)
			tick_states[4] = skipping
		_head_frame(main, now + roundi((tick - 1) * 1000.0 / 30.0), tick_states)
		_head_frame(main, now + roundi((tick - 1) * 1000.0 / 30.0 + 1000.0 / 60.0), {})
	_check("a head that is left out of some ticks does not make the ticks of the clock go faster", main.head_tick == 30, "%d ticks for 30 that went by" % main.head_tick)
	main.free()
	# 1c. A stretch in which no head says how many ticks went by (the heads jump more than 16 ticks, as after a long pause of the
	# network, or a snake dies and the first head to come back is a new one) is a break in the timeline, not a very late state:
	# the delay does not go up for it, and the clock of the heads does not go back.
	main = _heads_main()
	var break_own := {"position": Vector3(0, 0, 0), "heading": 0.0}
	var break_other := {"position": Vector3(20, 0, 20), "heading": 0.5}
	var worst_target := 0
	for frame in 480:
		var break_states := {}
		if frame < 120 and frame % 2 == 0:
			break_own = _walk_head(break_own, 0, 1)
			break_other = _walk_head(break_other, 1, 1)
			break_states = {1: break_own, 2: break_other}
		elif frame == 240:
			break_own = _walk_head(break_own, 0, 60)
			break_other = _walk_head(break_other, 0, 60)
			break_states = {1: break_own, 2: break_other}
		elif frame > 240 and frame % 2 == 0:
			break_own = _walk_head(break_own, 0, 1)
			break_other = _walk_head(break_other, 1, 1)
			break_states = {1: break_own, 2: break_other}
		_head_frame(main, now + roundi(frame * 1000.0 / 60.0), break_states)
		worst_target = maxi(worst_target, main.tuner.target_delay_ticks())
	_check("after a break in the timeline the delay of the heads stays at its smallest and the clock does not go back", worst_target <= 3 and main.playout.rewinds == 0, "target up to %d, %d rewinds" % [worst_target, main.playout.rewinds])
	main.free()
	# 1d. At 20 frames a second a head that is held (no extrapolation, no new state) is still: a step of the speed in a frame is
	# above the size of a jump, and it must not be taken for one.
	main = _heads_main()
	main.max_extrapolation_ms = 0
	var slow_own := {"position": Vector3(0, 0, 0), "heading": 0.0}
	var slow_other := {"position": Vector3(20, 0, 20), "heading": 0.0}
	var slow_fix := 0.0
	var slow_move := 0.0
	var slow_previous = null
	for frame in 100:
		var slow_states := {}
		if frame < 30 and frame % 2 == 0:
			slow_own = _walk_head(slow_own, 0, 2)
			slow_other = _walk_head(slow_other, 0, 2)
			slow_states = {1: slow_own, 2: slow_other}
		_head_frame(main, now + frame * 50, slow_states, Vector2.INF, 0.05)
		if frame >= 60:
			slow_fix = maxf(slow_fix, (main.heads[2]["fix"].value() as Vector2).length())
			var slow_shown = main.shown_position(2)
			if slow_previous != null:
				slow_move = maxf(slow_move, (slow_shown as Vector2).distance_to(slow_previous))
			slow_previous = slow_shown
	_check("a head that is held at 20 frames a second stays where it is, with no correction", slow_fix < 0.01 and slow_move < 0.01, "correction %s m, moved %s m a frame" % [slow_fix, slow_move])
	main.free()
	# 2. A pause of the network of 300 ms, and then the nine ticks at once: no step on the screen of more than half a meter.
	main = _heads_main()
	var drawn := _run_pause(main, 0, 9, 9)
	_check("after a pause of the network of 300 ms the other head does not step by more than half a meter, and the correction is gone later", drawn["biggest"] < 0.5 and drawn["fix_at_end"] == Vector2.ZERO and main.playout.rewinds == 0, "%s" % [drawn])
	main.free()
	# 3. A pause of the server of 300 ms, and then only one tick: the head went past where it is, and comes back without a step.
	main = _heads_main()
	drawn = _run_pause(main, 0, 9, 1)
	_check("after a pause of the server of 300 ms the other head, which was guessed ahead, comes back without a step of more than half a meter", drawn["biggest"] < 0.5 and drawn["fix_at_end"] == Vector2.ZERO and main.playout.rewinds == 1, "%s, %d rewinds" % [drawn, main.playout.rewinds])
	main.free()
	# 4. With no extrapolation the head stands still during the pause, as it did before.
	main = _heads_main()
	main.max_extrapolation_ms = 0
	drawn = _run_pause(main, 0, 9, 9)
	_check("with the extrapolation at zero the head stands still for the pause", drawn["still_frames"] >= 12, "%s" % [drawn])
	main.free()
	var guessing := _heads_main()
	var guessed := _run_pause(guessing, 0, 9, 9)
	_check("with the extrapolation at its default the head goes on during the pause", guessed["still_frames"] < 6 and guessing.max_extrapolation_ms == guessing.MAX_EXTRAPOLATION_MS and guessing.MAX_EXTRAPOLATION_MS > 0, "%s" % [guessed])
	guessing.free()
	# 5. The body of another snake goes with its head: the head is shown 0.8 m ahead of where the smoothing of the framework has it.
	main = _heads_main()
	var straight_own := {"position": Vector3(0, 0, 0), "heading": 0.0}
	var tail := {"position": Vector3(20, 0, 20), "heading": 0.5}
	var t := 1000
	for frame in 60:
		var states := {}
		if frame % 2 == 0:
			straight_own = _walk_head(straight_own, 0, 1)
			tail = _walk_head(tail, 1, 1)
			states = {1: straight_own, 2: tail}
		var shown_before = main.shown_position(2)
		var framework: Vector2 = (shown_before - Vector2(0.8, 0)) if shown_before != null else Vector2.INF
		_head_frame(main, t + roundi(frame * 1000.0 / 60.0), states, framework)
	var shift: Vector2 = main.body_shift.get(3, Vector2.ZERO)
	var final_shown: Vector2 = main.shown_position(2)
	var segment_at: Vector2 = main.shifted_segment_position(3, Vector2(50, 50))
	_check("the body of the other snake is shifted with its head: the shift is the head shown minus the head of the framework, and it is the same for every segment", shift.length() > 0.5 and shift.length() < 1.5 and segment_at.distance_to(Vector2(50, 50) + shift) < 1e-6 and main.shifted_segment_position(9, Vector2(50, 50)) == Vector2(50, 50), "%s, %s" % [shift, segment_at])
	# 6. A head that jumps by 10 m is another head: the history goes, and nothing slides.
	var jumped_to := Vector3(60, 0, 60)
	main.observe_head(2, Vector2(jumped_to.x, jumped_to.z), 1.0)
	main.settle_heads(t + 2000, 1.0 / 60.0)
	_check("a head that jumps by 10 m loses its history and leaves no correction behind", main.heads[2]["track"].count() == 1 and main.heads[2]["fix"].value() == Vector2.ZERO and (main.shown_position(2) as Vector2).distance_to(Vector2(60, 60)) < 3.0, "%d states, %s, %s" % [main.heads[2]["track"].count(), main.heads[2]["fix"].value(), main.shown_position(2)])
	# 7. A lost connection forgets all of it.
	main._forget_entities()
	_check("a lost connection forgets the heads, the clock, the delay and the shifts", main.heads.is_empty() and not main.playout.is_running() and main.tuner.target_delay_ticks() == 2 and main.body_shift.is_empty() and main.playout.stalls == 0)
	# 8. The line of statistics of a client with nothing in it.
	var line: String = main.stats_text()
	_check("the line of statistics of a new client has the group of the heads", line.contains("heads delay target 2 ticks, shown 0.0 ticks, extrapolating 0.0, stalls 0, rewinds 0"), line)
	main.free()


# A pause of the stream: 40 frames of one state a tick, `pause_ticks` ticks with no states at all (a pause of 300 ms is 9), and then
# `arrive_ticks` ticks of the head at once (9 after a pause of the network, which went on running, and 1 after a pause of the
# server, which did not run the ticks that it missed) and 60 frames more. Returns what happened on the screen to the other head.
func _run_pause(main: Node, _unused: int, pause_ticks: int, arrive_ticks: int) -> Dictionary:
	var own := {"position": Vector3(0, 0, 0), "heading": 0.0}
	var other := {"position": Vector3(20, 0, 20), "heading": 0.5}
	var frame := 0
	var biggest := 0.0
	var still := 0
	var longest_still := 0
	var previous = null
	var now := 1000
	var total := 40 + 2 * pause_ticks + 80
	var resume := 40 + 2 * pause_ticks
	while frame < total:
		var states := {}
		var live := frame < 40 and frame % 2 == 0
		if live or frame == resume:
			var ticks := 1 if live else arrive_ticks
			own = _walk_head(own, 0, ticks)
			other = _walk_head(other, 1, ticks)
			states = {1: own, 2: other}
		elif frame > resume and (frame - resume) % 2 == 0:
			own = _walk_head(own, 0, 1)
			other = _walk_head(other, 1, 1)
			states = {1: own, 2: other}
		_head_frame(main, now + roundi(frame * 1000.0 / 60.0), states)
		var shown = main.shown_position(2)
		if previous != null and shown != null:
			var step: float = shown.distance_to(previous)
			if frame > 45:
				biggest = maxf(biggest, step)
				if step < 0.01:
					still += 1
					longest_still = maxi(longest_still, still)
				else:
					still = 0
		previous = shown
		frame += 1
	return {"biggest": biggest, "still_frames": longest_still, "fix_at_end": main.heads[2]["fix"].value()}


# What world_view.gd collects from a stand-in for main.gd when the snake of the player has a body of its own.
func _check_own_body_drawing() -> void:
	var script := GDScript.new()
	script.source_code = """extends Node
var entities := {}
var props := {}
var scores := {7: 1024, 3: 0}
var blips := {}
var own_owner := 7
var own_head := 5
var client := self
func get_property(id: int, property: String) -> Variant:
	return props.get(id, {}).get(property, null)
func score_of(owner_id: int) -> int:
	return scores.get(owner_id, 0)
func shown_position(id: int) -> Variant:
	return props[id]["position"]
func shown_heading(_id: int) -> Variant:
	return 0.0
func view_rect() -> Rect2:
	return Rect2(-50, -50, 100, 100)
func own_body_points() -> PackedVector2Array:
	return PackedVector2Array([Vector2(9, 0), Vector2(8, 0)])
"""
	script.reload()
	var fake := Node.new()
	fake.set_script(script)
	fake.entities = {1: {"kind": SnakeLogic.KIND_SEGMENT, "owner": 7}, 2: {"kind": SnakeLogic.KIND_SEGMENT, "owner": 3}, 5: {"kind": SnakeLogic.KIND_HEAD, "owner": 7}}
	fake.props = {1: {"position": Vector2(1, 1)}, 2: {"position": Vector2(5, 0)}, 5: {"position": Vector2(10, 0)}}
	var view := Node2D.new()
	view.set_script(load("res://world_view.gd"))
	view.main = fake
	view._collect()
	var own_count := 0
	var others := 0
	for i in view.segment_positions.size():
		if view.segment_own[i] == 1:
			own_count += 1
		else:
			others += 1
	var own_radius_ok: bool = own_count == 2 and view.segment_positions.has(Vector2(9, 0)) and view.segment_positions.has(Vector2(8, 0)) and not view.segment_positions.has(Vector2(1, 1))
	var other_ok: bool = others == 1 and view.segment_positions.has(Vector2(5, 0))
	var radii_ok := true
	for i in view.segment_positions.size():
		if view.segment_own[i] == 1:
			radii_ok = radii_ok and _near(view.segment_radii[i], SnakeLogic.segment_radius(1024))
	_check("your body is drawn from the path of your head, with the radius of your score, and the segments that the server sends for it are not", own_radius_ok and other_ok and radii_ok, "%d own, %d others, %s" % [own_count, others, view.segment_positions])
	view.free()
	fake.free()
