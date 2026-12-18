# SPDX-License-Identifier: Apache-2.0
# The snake client: connects to a snake server, steers your snake with A and D (or the arrow keys), and keeps what
# the other scripts draw. The head of your snake moves at once, on the client's own guess of where the server will
# put it, and its body is laid along the path of that head. The heads of the others are shown by a clock of their own,
# which keeps a delay that follows how late the states come, and which guesses where a head is for a short while when
# no new state arrives; their bodies follow them. Everything else is shown a few ticks in the past, smoothed between two
# states of the server. The other scripts only read what is kept here: nothing but this one talks to the network.
extends Node2D

const DEFAULT_HOST := "127.0.0.1"
const DEFAULT_PORT := 7777
# The server runs at 30 ticks a second. The bodies and the rest, but not your own head, are shown a few ticks behind the
# newest state, so that there are states to move between. The framework chooses how many, from how late the states come:
# from 2 ticks (about 66 ms) when the network is calm up to 8 (about 266 ms) when it is not. The heads of the others follow
# the same delay (see settle_heads), and their bodies are moved to follow them.
const INTERPOLATION_MIN_DELAY_TICKS := 2
const INTERPOLATION_MAX_DELAY_TICKS := 8
const INTERPOLATION_SNAP_DISTANCE := 2.5
# How long a correction of the prediction of your own head takes to fade (seconds): OWN_CORRECTION_SECONDS for a small
# error, up to OWN_CORRECTION_MAX_SECONDS for one as big as the snap distance, in proportion (what the network leaves
# after a pause is big, and is spread over more frames). The heading slides in the same time. And the distance from
# which the head jumps to the server instead of sliding (meters).
const OWN_CORRECTION_SECONDS := 0.15
const OWN_CORRECTION_MAX_SECONDS := 0.4
const OWN_SNAP_DISTANCE := 2.0
# How long a head with no new state may be guessed past its last state, in ms (the server often stops for a
# moment, and it does not run the ticks that it missed).
const MAX_EXTRAPOLATION_MS := 300
# The same two numbers for the heads of the others: what the guess gets wrong, or the clock going back, is a jump that
# fades out instead of being drawn at once, and a jump above the distance is not smoothed.
const HEAD_CORRECTION_SECONDS := 0.15
const HEAD_SNAP_DISTANCE := 3.0
# A step of a shown head that is this much away from what its heading and the speed give is a jump to correct, in meters.
const HEAD_JUMP_THRESHOLD := 0.25
# The server is silent about the inputs for this long (ms, see TesseraClient.get_input_round_trip) and the next inputs count
# as lost: each frame that sends one while that lasts adds one to inputs_lost.
const LOST_AFTER_MS := 2000

var client := TesseraClient.new()
var inputs_lost := 0  # the inputs that went out while the server had been silent for LOST_AFTER_MS, since the connection began
var own_trail := BodyTrail.new()  # the path of the head of your snake as it is drawn, which the body is laid along
# head id -> {"track": HeadTrack, "fix": Correction, "last_position", "last_heading", "framework" (where the framework smooths it),
# "shown", "shown_heading", "raw" (null before the first), "tick", "own"}
var heads := {}
var playout := Playout.new()  # the clock that the heads of the others are shown by
var head_ids := {}  # the ids of the heads that are known, so that each frame does not go through all of the entities
var body_shift := {}  # owner_id -> how far the head of that snake is shown from the head that the framework smooths, which its body goes with
var max_extrapolation_ms := MAX_EXTRAPOLATION_MS
var _last_arrival_ms := -1  # when the heads last had a state, in ms of Time.get_ticks_msec()
var head_tick := 0  # the tick of the newest state of the heads, counted from the first one that arrived
var _pending := []  # the states of the heads that arrived in this frame, until settle_heads gives them their tick
var state := SnakeLogic.State.MENU
var entities := {}  # entity id -> {"kind": SnakeLogic.KIND_*, "owner": int}
var blips := {}  # owner_id -> entity id of its blip, one for each snake that is alive
var own_head := -1  # the head of your snake, while it is alive
var own_blip := -1
var own_owner := -1  # the number the server gave this connection, once connected: the owner_id of your snake
var last_score := 0  # the score of the last snake of yours, for the screen of the death
var last_position := Vector2.ZERO  # where the head of your snake was last seen
var last_heading := 0.0
var own_view_scale := 1.0  # how many times the window of the camera the view is, on its way to what the snake has earned
var blip_scores := {}  # owner_id -> the score on its blip, for every snake that is alive, read again each frame
var player_name_text := ""
var host := DEFAULT_HOST
var port := DEFAULT_PORT
var forced_turn := -1  # 0xFF, 0 or 1 when --turn= asks for a turn that never changes; -1 for the keys
var show_stats := false
var pointer_steers := false  # true after the pointer moved, until a key asks for a direction
var left_on_purpose := false  # set when the game closes the connection itself: then it does not try to come back
var attempt := 0  # how many tries in a row have been scheduled since the connection was last up
var retry_at := -1  # when the next try is due, in milliseconds of Time.get_ticks_msec(); negative when none is waiting
var port_error := ""  # set when --port= is not a port: it is shown and no connection is tried
var was_connected := false
var input_clock := 0.0
var stats_clock := 0.0
var connection_line := ""  # the small line under the score: connecting, reconnecting, refused

@onready var camera: Camera2D = $Camera
@onready var menu = $Menu


func _ready() -> void:
	$Hud.main = self
	$Hud/Minimap.main = self
	# snake_schema.gd is made from schema.json by tessera_schema, the file the server is made from too, so both
	# describe the entities in the same way (the hash tells when they do not).
	client.schema = SnakeSchema.create()
	# Before connecting is fine: the setting stays through a reconnection.
	if client.set_interpolation(INTERPOLATION_MIN_DELAY_TICKS, INTERPOLATION_SNAP_DISTANCE, INTERPOLATION_MAX_DELAY_TICKS) != OK:
		push_warning("No interpolation: " + client.get_last_error())
	apply_correction_settings()
	client.entity_appeared.connect(_on_entity_appeared)
	client.entity_removed.connect(_on_entity_removed)
	client.connected.connect(_on_connected)
	client.disconnected.connect(_on_disconnected)
	client.rejected.connect(_on_rejected)
	RenderingServer.set_default_clear_color(Color(0.02, 0.02, 0.04))
	get_viewport().size_changed.connect(_update_zoom)
	_update_zoom()

	var given_name := apply_arguments(OS.get_cmdline_user_args())
	if port_error != "":
		push_error(port_error)
	if given_name != "":
		# --name= skips the screen of the name and does not remember it.
		_start(given_name)
	else:
		menu.submitted.connect(_on_name_submitted)
		menu.open(SnakeLogic.load_name(SnakeLogic.NAME_FILE))


# Sets how the extension corrects the prediction of your head. Before connecting is fine: they stay through a
# reconnection.
func apply_correction_settings() -> void:
	# The longest time cannot be below the other one, so it goes back to "the same" first, and is set last.
	client.smoothing_max_seconds = 0.0
	client.smoothing_seconds = OWN_CORRECTION_SECONDS
	client.smoothing_max_seconds = OWN_CORRECTION_MAX_SECONDS
	client.snap_distance = OWN_SNAP_DISTANCE
	if client.get_last_error() != "":
		push_warning("Correction settings: " + client.get_last_error())


# Takes --host=, --port=, --name=, --turn=left|right and --stats from the arguments. A port that is not a port is
# reported in port_error, once, and no connection is tried with it. Returns the name that was given, or "".
func apply_arguments(arguments: PackedStringArray) -> String:
	var given_name := ""
	for argument in arguments:
		if argument.begins_with("--host="):
			host = argument.substr(7)
		elif argument.begins_with("--port="):
			var value := SnakeLogic.parse_port(argument.substr(7))
			if value < 0:
				port_error = "--port=%s is not a port: use a whole number from 1 to 65535" % argument.substr(7)
			else:
				port = value
				port_error = ""
		elif argument.begins_with("--name="):
			var text := argument.substr(7)
			if SnakeLogic.name_error(text) == "":
				given_name = text
			else:
				push_warning("--name=%s is not a name: %s" % [text, SnakeLogic.NAME_ERROR])
		elif argument == "--turn=left":
			forced_turn = 0xFF
		elif argument == "--turn=right":
			forced_turn = 1
		elif argument == "--stats":
			show_stats = true
	return given_name


func _on_name_submitted(text: String) -> void:
	SnakeLogic.save_name(SnakeLogic.NAME_FILE, text)
	_start(text)


# The name is settled: from here on it is sent to the server, and the connection is made.
func _start(text: String) -> void:
	player_name_text = text
	state = SnakeLogic.State.CONNECTING
	_try_to_connect()


func _process(delta: float) -> void:
	# Nothing is read from the network, and no signal is sent, until poll() is called.
	client.poll()
	# The next try is made here, never from a signal: connecting from inside one would throw away the signals that
	# are still waiting to be sent. The wait is an absolute time, so a try that blocks does not shorten the next wait.
	var now := Time.get_ticks_msec()
	if SnakeLogic.retry_is_due(retry_at, now):
		retry_at = -1
		_try_to_connect()
	_read_heads(now, delta)
	_refresh_blip_scores()
	_send_input(delta)
	_follow_own_head(delta)
	_update_connection_line()
	if show_stats:
		stats_clock += delta
		if stats_clock >= 1.0:
			stats_clock = fmod(stats_clock, 1.0)
			print(stats_text())


# Sends the turn as the first byte of an input, 30 times a second while connected, straight ahead included: the
# prediction counts one step for each input, so the client sends one for every tick of the server. While the server
# has not shown the name of the player on the blip, the name goes after the turn, in every input: an input can be
# lost on the way.
func _send_input(delta: float) -> void:
	if client.get_state() != TesseraClient.State.CONNECTED or state == SnakeLogic.State.MENU:
		return
	input_clock += delta
	if input_clock < 1.0 / SnakeLogic.TICK_RATE:
		return
	input_clock = fmod(input_clock, 1.0 / SnakeLogic.TICK_RATE)
	var turn := forced_turn
	if turn < 0:
		turn = SnakeLogic.steer_byte(last_heading, _wanted_direction())
	var sequence := client.send_input(SnakeLogic.name_input(turn, "" if name_is_confirmed() else player_name_text))
	if sequence > 0:
		note_input_sent(client.get_input_round_trip())


# The client of the framework measures the round trip of the inputs (TesseraClient.get_input_round_trip: the time from
# sending an input to the state that shows the server used it, with up to two ticks of the server in it) and the game only
# shows it. An input that goes out while the server has been silent about them for LOST_AFTER_MS counts as lost.
func note_input_sent(round_trip: Dictionary) -> void:
	if int(round_trip.get("silent_ms", 0)) >= LOST_AFTER_MS:
		inputs_lost += 1


# Where the player wants the snake to go, as a direction on the ground. The keys come first: W, A, S and D (or the arrows)
# are directions on the screen, whichever way the snake looks, and two of them together make a diagonal. With no key
# down, the pointer decides if it has moved since the last key was pressed, and the snake goes towards it. Otherwise
# nothing is asked for and the snake goes straight.
func _wanted_direction() -> Vector2:
	var up := Input.is_physical_key_pressed(KEY_W) or Input.is_physical_key_pressed(KEY_UP)
	var down := Input.is_physical_key_pressed(KEY_S) or Input.is_physical_key_pressed(KEY_DOWN)
	var left := Input.is_physical_key_pressed(KEY_A) or Input.is_physical_key_pressed(KEY_LEFT)
	var right := Input.is_physical_key_pressed(KEY_D) or Input.is_physical_key_pressed(KEY_RIGHT)
	var from_keys := SnakeLogic.key_direction(up, down, left, right)
	if from_keys != Vector2.ZERO:
		return from_keys
	if pointer_steers:
		return SnakeLogic.mouse_direction(last_position, get_global_mouse_position())
	return Vector2.ZERO


# A moving pointer takes the steering, and a key that asks for a direction gives it back to the keys.
func _input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		pointer_steers = true
	elif event is InputEventKey and event.pressed and not event.echo:
		if event.physical_keycode in [KEY_W, KEY_A, KEY_S, KEY_D, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT]:
			pointer_steers = false


# True once the blip of your own snake shows your name: then the server has it.
func name_is_confirmed() -> bool:
	if own_blip < 0:
		return false
	var code = client.get_property(own_blip, "name")
	return code != null and int(code) == SnakeLogic.encode_name(player_name_text)


# The head of the snake is where the camera looks, and the score and the place are kept for the screen of the death.
func _follow_own_head(delta: float) -> void:
	if own_head >= 0:
		var where = shown_position(own_head)
		if where != null:
			last_position = where
			var heading = shown_heading(own_head)
			if heading != null:
				last_heading = heading
			note_own_head_shown(where, last_heading)
		var score = client.get_property(own_head, "score")
		if score != null:
			last_score = int(score)
	camera.position = last_position
	# The camera widens as the snake grows, slowly, because the server sends what is further out a moment later, and it
	# narrows at once. Without a snake it is the plain window.
	var wanted := SnakeLogic.view_scale(last_score) if own_head >= 0 else 1.0
	var eased := SnakeLogic.ease_view_scale(own_view_scale, wanted, delta)
	if eased != own_view_scale:
		own_view_scale = eased
		_update_zoom()


func _update_zoom() -> void:
	camera.zoom = Vector2.ONE * zoom_for_window(get_viewport_rect().size)


# How many pixels are one meter in a window of this size, for the view the snake has now.
func zoom_for_window(size: Vector2) -> float:
	return SnakeLogic.zoom_for(size, own_view_scale)


# The score of the snake of an owner, for how wide it is drawn: your own from your own head (without waiting for the
# blip), the others from their blips, which every client has wherever the snake is, and 0 for one that is not known.
func score_of(owner_id: int) -> int:
	if owner_id == own_owner:
		return last_score
	return int(blip_scores.get(owner_id, 0))


func _refresh_blip_scores() -> void:
	blip_scores.clear()
	for owner_id in blips:
		var score = client.get_property(blips[owner_id], "score")
		if score != null:
			blip_scores[owner_id] = int(score)


# The head of your snake is drawn here now: the path that its body is laid along goes through it. The first one of a
# snake starts the path (a new snake lies straight behind its head).
func note_own_head_shown(where: Vector2, heading: float) -> void:
	if own_trail.point_count() == 0:
		own_trail.reset(where, heading)
	else:
		own_trail.push(where)


# How many segments the body of your snake has, as the rules count them from its score. The server shows your own
# segments only near the head, so counting the ones in view would cut off a long snake that turns back.
func own_segment_count() -> int:
	return mini(SnakeLogic.MAX_SEGMENTS, 1 + last_score / SnakeLogic.POINTS_PER_SEGMENT)


# The body of your snake, as it is drawn: a point for each segment, laid along the path of the head that is shown, so it
# is where the head has just been and not where the server last saw the segments (a round trip ago). Nothing while there
# is no head.
func own_body_points() -> PackedVector2Array:
	if own_head < 0:
		return PackedVector2Array()
	return own_trail.lay(own_segment_count(), SnakeLogic.SPACING)


# The path of the head is forgotten, because there is no head any more.
func forget_own_body() -> void:
	own_trail.clear()


# Reads the newest state of every head from the client and lets the heads move on by this frame. Your own head is read
# too, because its states say when the server's ticks arrive, but it is not drawn from them.
func _read_heads(now_ms: int, delta: float) -> void:
	for id in head_ids:
		var where = client.get_property(id, "position")
		var heading = client.get_property(id, "heading")
		if where == null or heading == null:
			continue
		var smoothed = client.get_interpolated_property(id, "position")
		observe_head(id, Vector2(where.x, where.z), float(heading), Vector2.INF if smoothed == null else Vector2(smoothed.x, smoothed.z))
	settle_heads(now_ms, delta)


# The newest state of a head, as the server sent it (and, for the head of another snake, where the smoothing of the framework
# has it now). It is kept for settle_heads when it is not the one that was seen last.
func observe_head(id: int, position: Vector2, heading: float, framework_position := Vector2.INF) -> void:
	var entry = heads.get(id)
	if entry == null:
		entry = {"track": HeadTrack.new(), "fix": Correction.new(HEAD_CORRECTION_SECONDS, HEAD_SNAP_DISTANCE),
			"last_position": position, "last_heading": heading, "framework": framework_position,
			"shown": null, "shown_heading": null, "raw": null, "tick": 0.0, "own": id == own_head}
		heads[id] = entry
		_pending.append({"id": id, "n": 0, "position": position, "heading": heading})
		return
	entry["framework"] = framework_position
	entry["own"] = id == own_head
	if position == entry["last_position"] and heading == entry["last_heading"]:
		return
	var n := SnakeLogic.ticks_between(entry["last_position"], entry["last_heading"], position, heading)
	entry["last_position"] = position
	entry["last_heading"] = heading
	_pending.append({"id": id, "n": n, "position": position, "heading": heading})


# The delay that the framework keeps for the others now, which the clock of the heads aims at too. Before there is a
# connection it has nothing to say, and the shortest counts.
func head_delay_ticks() -> int:
	return maxi(int(client.get_interpolation_stats().get("delay_target_ticks", 0)), INTERPOLATION_MIN_DELAY_TICKS)


# A frame of the heads. The states that arrived since the last one count as one arrival, and the ticks that went by
# are the least that any of the heads says (a head that was left out of a tick says more than the others, and the least is
# what the clock of the server went through for sure). Then the clock goes on, and every head of another snake is
# worked out from its history at the tick the clock shows: what that gets wrong, or what the clock going back does,
# is a jump, and the jump fades out. The body of each snake is moved by how far its head is from the one that the
# framework smooths.
func settle_heads(now_ms: int, delta: float) -> void:
	var advance := 0
	for state in _pending:
		if state["n"] > 0:
			advance = state["n"] if advance == 0 else mini(advance, state["n"])
	# No head says how many ticks went by (they jumped, or a new head came back alone): the clock goes on from the time that
	# passed: this is a break in the timeline, not a late state.
	var broken := not _pending.is_empty() and advance == 0
	if broken:
		advance = 1 if _last_arrival_ms < 0 else maxi(1, roundi(float(now_ms - _last_arrival_ms) * SnakeLogic.TICK_RATE / 1000.0))
	if advance > 0:
		_last_arrival_ms = now_ms
	head_tick += advance
	for state in _pending:
		var entry: Dictionary = heads[state["id"]]
		if state["n"] < 0:
			# A head that jumped, or a number that is another head now: what is known of it does not go with the new state.
			entry["track"].clear()
			entry["fix"].clear()
			entry["raw"] = null
		entry["track"].add(head_tick, state["position"], state["heading"])
	_pending.clear()
	if advance > 0:
		playout.on_arrival(head_tick)
		playout.set_delay(float(head_delay_ticks()))
	playout.max_extrapolation_ticks = float(max_extrapolation_ms) * SnakeLogic.TICK_RATE / 1000.0
	playout.advance(delta)
	if not playout.is_running():
		return
	for id in heads:
		var entry: Dictionary = heads[id]
		if entry["own"]:
			continue
		var shown_tick := playout.display_tick()
		var sample: Dictionary = entry["track"].sample(shown_tick, playout.max_extrapolation_ticks)
		if sample.is_empty():
			continue
		var raw: Vector2 = sample["position"]
		var heading: float = sample["heading"]
		if entry["raw"] != null and not sample["held"]:
			# What the head walks while the clock goes on, as it does in a frame (none when the clock is held at its limit; a clock that jumps
			# is not walking, and what the head does with it is a jump to correct).
			var ticks_gone := clampf(shown_tick - entry["tick"], 0.0, delta * SnakeLogic.TICK_RATE * (1.0 + Playout.RATE_ADJUST))
			var expected: Vector2 = Vector2.from_angle(heading) * SnakeLogic.SPEED / SnakeLogic.TICK_RATE * ticks_gone
			var jump: Vector2 = (raw - entry["raw"]) - expected
			if jump.length() > HEAD_JUMP_THRESHOLD:
				entry["fix"].add(-jump)
		entry["raw"] = raw
		entry["tick"] = shown_tick
		entry["fix"].step(delta)
		entry["shown"] = raw + entry["fix"].value()
		entry["shown_heading"] = heading
		var owner_id: int = entities.get(id, {}).get("owner", -1)
		var framework: Vector2 = entry["framework"]
		if owner_id >= 0 and framework != Vector2.INF:
			body_shift[owner_id] = entry["shown"] - framework


# Where a segment of the snake of this owner is drawn, given where the framework smooths it: moved with the head.
func shifted_segment_position(owner_id: int, framework_position: Vector2) -> Vector2:
	return framework_position + body_shift.get(owner_id, Vector2.ZERO)


# Where an entity is drawn, in meters (x and z of the world): your own head where the prediction says, the heads of the
# others where their clock says, the rest where the smoothing says, and what does not move (food, blips) where the
# server last put it. Null when the entity is not known.
func shown_position(id: int) -> Variant:
	var value = null
	var info: Dictionary = entities.get(id, {})
	if info.is_empty():
		return null
	match info["kind"]:
		SnakeLogic.KIND_HEAD:
			if id != own_head and heads.has(id) and heads[id]["shown"] != null:
				return heads[id]["shown"]
			value = client.get_predicted_property(id, "position") if id == own_head else client.get_interpolated_property(id, "position")
		SnakeLogic.KIND_SEGMENT:
			value = client.get_interpolated_property(id, "position")
			if value != null:
				return shifted_segment_position(info["owner"], Vector2(value.x, value.z)) if info["owner"] != own_owner else Vector2(value.x, value.z)
		_:
			value = client.get_property(id, "position")
	if value == null:
		value = client.get_property(id, "position")
	return null if value == null else Vector2(value.x, value.z)


# Which way a head looks, in radians; null if it is not known.
func shown_heading(id: int) -> Variant:
	if id != own_head and heads.has(id) and heads[id]["shown_heading"] != null:
		return heads[id]["shown_heading"]
	var value = client.get_predicted_property(id, "heading") if id == own_head else client.get_interpolated_property(id, "heading")
	if value == null:
		value = client.get_property(id, "heading")
	return value


func _on_entity_appeared(id: int) -> void:
	var kind := SnakeLogic.kind_of(client, id)
	var owner_value = client.get_property(id, "owner")
	var owner_id := -1 if owner_value == null else int(owner_value)
	entities[id] = {"kind": kind, "owner": owner_id}
	if kind == SnakeLogic.KIND_HEAD:
		head_ids[id] = true
	var mine := owner_id >= 0 and owner_id == own_owner
	if kind == SnakeLogic.KIND_BLIP:
		blips[owner_id] = id
		if mine:
			own_blip = id
	elif kind == SnakeLogic.KIND_HEAD and mine:
		own_head = id
		state = SnakeLogic.State.ALIVE
		# The prediction needs the heading as well as the position, because the head turns. It starts with the first
		# state that arrives after this, which the server sends as soon as it has an input to confirm.
		if client.set_prediction(id, PackedStringArray(["position", "heading"]), SnakeLogic.predict) != OK:
			push_warning("No prediction: " + client.get_last_error())


func _on_entity_removed(id: int) -> void:
	var info: Dictionary = entities.get(id, {})
	entities.erase(id)
	if info.is_empty():
		return
	if info["kind"] == SnakeLogic.KIND_BLIP:
		if blips.get(info["owner"], -1) == id:
			blips.erase(info["owner"])
		if id == own_blip:
			own_blip = -1
	elif info["kind"] == SnakeLogic.KIND_HEAD and id != own_head:
		heads.erase(id)
		_pending = _pending.filter(func(state): return state["id"] != id)
		head_ids.erase(id)
		body_shift.erase(info["owner"])
	elif id == own_head:
		# The head of your snake is gone: it died. The server does not say why, and makes a new one a moment later.
		own_head = -1
		heads.erase(id)
		head_ids.erase(id)
		own_trail.clear()
		client.clear_prediction()
		state = SnakeLogic.State.DEAD


func _on_connected() -> void:
	was_connected = true
	own_owner = client.get_connection_id()
	attempt = 0
	retry_at = -1
	connection_line = ""
	print("Connected to the server")


# This comes when a connection drops and also when a try to connect fails, so it is where the next try is scheduled.
func _on_disconnected() -> void:
	if was_connected:
		print("Lost the connection to the server")
	else:
		print("Could not reach the server")
	was_connected = false
	_forget_entities()
	_schedule_reconnect()


# A server that refuses on purpose (a different schema, no room left) would refuse again: no more tries.
func _on_rejected(reason: String) -> void:
	retry_at = -1
	connection_line = "refused: " + reason
	push_warning("The server refused the connection: " + reason)


func _forget_entities() -> void:
	entities.clear()
	blips.clear()
	blip_scores.clear()
	own_head = -1
	own_blip = -1
	forget_own_body()
	heads.clear()
	head_ids.clear()
	body_shift.clear()
	_pending.clear()
	head_tick = 0
	_last_arrival_ms = -1
	playout.reset()
	inputs_lost = 0
	if state != SnakeLogic.State.MENU:
		state = SnakeLogic.State.CONNECTING


func _schedule_reconnect() -> void:
	if SnakeLogic.wants_reconnect(client.get_state(), left_on_purpose):
		attempt += 1
		retry_at = SnakeLogic.retry_deadline(Time.get_ticks_msec(), SnakeLogic.reconnect_delay(attempt, randf()))


func _try_to_connect() -> void:
	if port_error != "":
		return
	connection_line = "connecting"
	var error := client.connect_to(host, port)
	if error != OK:
		# No signal follows an error, so nothing else would schedule the next try.
		push_warning("Could not connect: " + client.get_last_error())
		_schedule_reconnect()


func _update_connection_line() -> void:
	if port_error != "":
		connection_line = port_error
	elif retry_at >= 0:
		connection_line = SnakeLogic.reconnect_text(SnakeLogic.retry_seconds_left(retry_at, Time.get_ticks_msec()), attempt)
	elif client.get_state() == TesseraClient.State.CONNECTED:
		connection_line = ""


# Closing the window ends the connection on purpose, and nothing is tried again after that.
func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST:
		_leave()


func _exit_tree() -> void:
	_leave()


func _leave() -> void:
	left_on_purpose = true
	retry_at = -1
	client.disconnect_from_server()


# One entry for each blip, for the leaderboard and the minimap: {"owner", "score", "name" (the number), "position"
# (x and z, in meters, as the server rounded it)}.
func blip_entries() -> Array:
	var result := []
	for owner_id in blips:
		var id: int = blips[owner_id]
		var where = client.get_property(id, "position")
		var score = client.get_property(id, "score")
		var code = client.get_property(id, "name")
		if where == null or score == null or code == null:
			continue
		result.append({"owner": owner_id, "score": int(score), "name": int(code), "position": Vector2(where.x, where.z)})
	return result


# The part of the world the camera shows, in meters.
func view_rect() -> Rect2:
	var size := get_viewport_rect().size / camera.zoom
	return Rect2(camera.position - size / 2.0, size)


# How many entities of each kind there are, for the line of statistics.
func counts_by_kind() -> Dictionary:
	var counts := {SnakeLogic.KIND_HEAD: 0, SnakeLogic.KIND_SEGMENT: 0, SnakeLogic.KIND_FOOD: 0, SnakeLogic.KIND_BLIP: 0}
	for id in entities:
		var kind: int = entities[id]["kind"]
		counts[kind] = counts.get(kind, 0) + 1
	return counts


func state_name() -> String:
	return SnakeLogic.State.keys()[state].to_lower()


# The group "ping" of the statistics: what the client measures, and the inputs that were counted as lost.
func ping_group() -> Dictionary:
	return SnakeLogic.ping_fields(client.get_input_round_trip(), inputs_lost)


# One line about the client, for --stats and for F3 on the screen (SnakeLogic.stats_line says how it looks).
func stats_text() -> String:
	var counts := counts_by_kind()
	var shown_name := ""
	if own_blip >= 0:
		# The property is null when the blip is gone or has no value yet.
		var code = client.get_property(own_blip, "name")
		if code != null:
			shown_name = SnakeLogic.decode_name(int(code))
	return SnakeLogic.stats_line({
		"state": state_name(), "heads": counts[SnakeLogic.KIND_HEAD], "segments": counts[SnakeLogic.KIND_SEGMENT],
		"food": counts[SnakeLogic.KIND_FOOD], "blips": counts[SnakeLogic.KIND_BLIP], "own_head": own_head,
		"name": shown_name, "fps": Engine.get_frames_per_second(),
		"ping": ping_group(),
		"smoothing": client.get_interpolation_stats(), "prediction": client.get_prediction_stats(),
		"playout": {"target": head_delay_ticks(), "lateness": float(client.get_interpolation_stats().get("lateness_ms", 0.0)), "shown": playout.lag_ticks(), "extrapolating": playout.extrapolating_ticks(),
			"stalls": playout.stalls, "rewinds": playout.rewinds}})
