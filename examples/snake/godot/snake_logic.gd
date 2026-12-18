# SPDX-License-Identifier: Apache-2.0
# The plain rules of the snake client: what it has to know about the game without asking the server, and the small
# conversions the screens need. Nothing here touches a node or the network, so check_snake.gd can test it without
# a window.
class_name SnakeLogic
extends RefCounted

# The numbers of the rules that the client copies. They have to be the same as in examples/snake/rules/rules.hpp:
# change them there and here together (the test of the client reads them from rules.hpp and says if they differ).
const SPEED := 6.0  # meters per second
const TURN_RATE := 3.0  # radians per second
const POINTS_PER_SEGMENT := 3
const MAX_SEGMENTS := 128
const SPACING := 1.0  # meters of the path of the head between one segment and the next
# How a snake grows and sees further, also copied from the rules (examples/snake/rules/rules.hpp): the radius of the head
# and of the segments goes from 1 times its size at 0 points to MAX_RADIUS_SCALE times at RADIUS_FULL_SCORE points, and a
# snake that has grown sees up to MAX_VIEW_SCALE times the window. Change them there and here together.
const MAX_RADIUS_SCALE := 4.0
const RADIUS_FULL_SCORE := 1024
const MAX_VIEW_SCALE := 1.0  # at most 2: the rules refuse more, because the observers of the server cover no more
# The size of a new snake, in meters: the segments are this big, and the head is drawn a little bigger.
const SEGMENT_BASE_RADIUS := 0.5
const HEAD_BASE_VISUAL_RADIUS := 0.65
# How far above the top of the head the labels float, in meters.
const BALLOON_GAP := 1.55
const NAME_GAP := 0.65
# The window widens by this much of its size in a second.
const VIEW_SCALE_RISE_PER_SECOND := 1.0
# The server runs at 30 ticks a second (--tick_rate= of snake_server).
const TICK_RATE := 30.0
# The world is a square of 2 * HALF_SIZE meters (Rules::half_size).
const HALF_SIZE := 200.0
# The most the server sends around the head of a player is 32 m; a window shows at most this much of the world.
const VIEW_WIDTH := 46.0
const VIEW_HEIGHT := 26.0
# A head this many radians from where it should look goes straight (a tick turns it 0.1), and a pointer closer than
# this many meters to the head asks for nothing.
const TURN_DEAD_ZONE := 0.06
const POINTER_MIN_DISTANCE := 0.5
const LEADERBOARD_LINES := 10
# A name is up to ten characters, from this alphabet. The position of a character plus one is its code, which has
# to match examples/snake/rules/name.hpp.
const NAME_MAX_CHARS := 10
const NAME_ALPHABET := "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_"
const NAME_FILE := "user://snake.cfg"
const NAME_ERROR := "Use 1 to 10 letters, digits or _"
# The state of the screen, not of the connection.
enum State { MENU, CONNECTING, ALIVE, DEAD }
# The kinds of entity, as the client tells them apart (the client is not told the type of an entity).
const KIND_UNKNOWN := 0
const KIND_HEAD := 1
const KIND_SEGMENT := 2
const KIND_FOOD := 3
const KIND_BLIP := 4
const COLORS := [
	Color(0.2, 0.85, 0.95),
	Color(0.95, 0.35, 0.55),
	Color(0.55, 0.9, 0.3),
	Color(0.98, 0.75, 0.2),
	Color(0.7, 0.5, 0.95),
]
# What the food looks like: a radius that grows with the points, and a soft light behind it.
const FOOD_BASE_RADIUS := 0.25
const FOOD_RADIUS_PER_VALUE := 0.04
const FOOD_VALUE_FOR_BIGGEST := 16.0
const FOOD_GLOW_SCALE := 2.2
const FOOD_GLOW_ALPHA := 0.2
# A piece that a dead snake left stands out for a while: bigger, with a bigger and brighter light, in the color of the
# snake that died.
const DROPPED_RADIUS_FACTOR := 1.7
const DROPPED_GLOW_SCALE := 3.2
const DROPPED_GLOW_ALPHA := 0.45
# These come from the client of the demo: after a connection drops, it tries again after 0.5 s, then 1 s, 2 s, 4 s,
# and every 5 s from then on, each wait shifted by up to 20 % either way, so that many clients that dropped together
# do not all knock at the same moment.
const RECONNECT_FIRST_DELAY := 0.5
const RECONNECT_MAX_DELAY := 5.0
const RECONNECT_JITTER := 0.2


# The movement rule of the server for one tick, for the head of the player: the first byte of the input is the turn
# (below zero is left, zero is straight, above zero is right), the head turns and then walks. This has to be the
# same rule as MoveSnakes in examples/snake/rules/world.cpp, in the same order; where the two differ, the server wins
# and the head is corrected. Only the first byte counts, so an input that carries a name works as well.
static func predict(state: Dictionary, input: PackedByteArray, dt: float) -> Dictionary:
	if input.is_empty():
		return state
	var position: Vector3 = state["position"]
	var heading: float = state["heading"]
	heading = wrapf(heading + signi(input.decode_s8(0)) * TURN_RATE * dt, -PI, PI)
	position.x += cos(heading) * SPEED * dt
	position.z += sin(heading) * SPEED * dt
	return {"position": position, "heading": heading}


# Two states of a head that are further apart than this many ticks are not blended: the head may have been
# somewhere else in between (a pause of the network, or an entity number that was used again).
const MAX_GAP_TICKS := 16


# How many ticks of the movement rule it takes a head to get from one state to the next, worked out from where the
# two states are: a head walks SPEED / TICK_RATE meters a tick, so the length of the curve between the states says
# how many ticks went by (the curve is a little longer than the straight line between them when the head turned).
# Returns -1 when the states cannot be connected by the rule (more than MAX_GAP_TICKS ticks apart, or too far
# or turned too much for the ticks that the length asks for): a head that jumped, or an entity number used again.
static func ticks_between(a_position: Vector2, a_heading: float, b_position: Vector2, b_heading: float) -> int:
	var step := SPEED / TICK_RATE
	var chord := a_position.distance_to(b_position)
	var turn := absf(wrapf(b_heading - a_heading, -PI, PI))
	var arc := chord
	if turn > 1e-6:
		arc = chord * (turn / 2.0) / sin(turn / 2.0)
	var ticks := maxi(1, roundi(arc / step))
	if ticks > MAX_GAP_TICKS or not is_plausible_move(chord, turn, ticks):
		return -1
	return ticks


# True if a head can have gone `chord` meters and turned `turn` radians (not signed) in `ticks` ticks, with some room
# for the rounding of the numbers that the server sends.
static func is_plausible_move(chord: float, turn: float, ticks: int) -> bool:
	var step := SPEED / TICK_RATE
	return ticks >= 1 and ticks <= MAX_GAP_TICKS and chord <= 1.5 * float(ticks) * step + 0.5 and turn <= float(ticks) * TURN_RATE / TICK_RATE + 0.05


# The direction on the screen that the keys ask for, as a vector on the ground (x to the right, z down the screen, which is
# also the way the heading grows): W or up is -z, S or down is +z, A or left is -x, D or right is +x, and keys that
# are down together add up (W and D make the diagonal). Keys that cancel give a zero vector.
static func key_direction(up: bool, down: bool, left: bool, right: bool) -> Vector2:
	var direction := Vector2.ZERO
	if up:
		direction.y -= 1.0
	if down:
		direction.y += 1.0
	if left:
		direction.x -= 1.0
	if right:
		direction.x += 1.0
	return direction


# The direction from the head to the pointer, both as points of the ground, or a zero vector when the pointer is
# nearly on the head (there is no direction to ask for then).
static func mouse_direction(head: Vector2, pointer: Vector2) -> Vector2:
	var direction := pointer - head
	return direction if direction.length() >= POINTER_MIN_DISTANCE else Vector2.ZERO


# The first byte of an input that turns a snake looking along `heading` towards `direction` (a vector on the ground): 0xFF
# is left, 1 is right, 0 is straight. The turn is the short way round, and a head that is within TURN_DEAD_ZONE radians of
# the direction goes straight, so that it does not shake. Exactly the opposite direction can be reached either way, and it
# is reached to the right. No direction means straight.
static func steer_byte(heading: float, direction: Vector2) -> int:
	if direction == Vector2.ZERO:
		return 0
	var difference := wrapf(direction.angle() - heading, -PI, PI)
	if absf(difference) <= TURN_DEAD_ZONE:
		return 0
	if absf(difference) >= PI - 1e-4:
		return 1
	return 1 if difference > 0.0 else 0xFF


# The input of one tick: the turn and, when there is a name to tell the server, the kind byte 1 and the characters.
static func name_input(turn_byte: int, text: String) -> PackedByteArray:
	var bytes := PackedByteArray([turn_byte & 0xFF])
	if text.is_empty():
		return bytes
	bytes.append(1)
	bytes.append_array(text.to_ascii_buffer())
	return bytes


# The number the server keeps for a name (the first character in the lowest six bits), or -1 if the text is not a
# name: empty, longer than ten characters, or with a character that is not in the alphabet.
static func encode_name(text: String) -> int:
	if text.is_empty() or text.length() > NAME_MAX_CHARS:
		return -1
	var code := 0
	for i in text.length():
		var symbol := NAME_ALPHABET.find(text[i])
		if symbol < 0:
			return -1
		code |= (symbol + 1) << (6 * i)
	return code


static func decode_name(code: int) -> String:
	var text := ""
	for i in NAME_MAX_CHARS:
		var symbol := (code >> (6 * i)) & 63
		if symbol == 0:
			break
		text += NAME_ALPHABET[symbol - 1]
	return text


# Empty when the text can be a name, otherwise the sentence the name screen shows.
static func name_error(text: String) -> String:
	return "" if encode_name(text) >= 0 else NAME_ERROR


# What is written for a player: the name, or "Player N" while the server has not been told one.
static func display_name(owner_id: int, code: int) -> String:
	var text := decode_name(code)
	return text if not text.is_empty() else "Player %d" % (owner_id + 1)


static func owner_color(owner_id: int) -> Color:
	return COLORS[posmod(owner_id, COLORS.size())]


# The head and the segments of a snake with this score, as the rules count them (Rules::SegmentsFor, and the head).
static func length_for_score(score: int) -> int:
	return 1 + mini(MAX_SEGMENTS, 1 + score / POINTS_PER_SEGMENT)


# How many times wider than a new snake one with this score is: the square root of the share of the way to the full
# score, so that the first points count most. This is Rules::RadiusScale in examples/snake/rules/rules.cpp.
static func radius_scale(score: int) -> float:
	var share := minf(float(score), float(RADIUS_FULL_SCORE)) / float(RADIUS_FULL_SCORE)
	return 1.0 + (MAX_RADIUS_SCALE - 1.0) * sqrt(share)


# The radius of the segments of a snake with this score, in meters (the head of the rules has the same radius).
static func segment_radius(score: int) -> float:
	return SEGMENT_BASE_RADIUS * radius_scale(score)


# The radius the head is drawn with: a little bigger than it is, as the head always was (dying is decided by the rules).
static func head_visual_radius(score: int) -> float:
	return HEAD_BASE_VISUAL_RADIUS * radius_scale(score)


# How many times the window of the camera a snake with this score sees: it follows the size of the snake. This is
# Rules::ViewScaleFor.
static func view_scale(score: int, max_scale := MAX_VIEW_SCALE) -> float:
	if MAX_RADIUS_SCALE <= 1.0:
		return 1.0
	return 1.0 + (max_scale - 1.0) * (radius_scale(score) - 1.0) / (MAX_RADIUS_SCALE - 1.0)


# The view scale that the camera uses on its way to the one it wants: it widens by about one a second at most, because
# the server takes a moment to send what is further out, and it narrows at once, because there is then less to show.
static func ease_view_scale(current: float, target: float, dt: float) -> float:
	if target <= current:
		return target
	return minf(target, current + VIEW_SCALE_RISE_PER_SECOND * dt)


# What a piece of food looks like: {"radius", "color", "glow_scale", "glow_alpha"}. A piece that a dead snake left
# (dropped_by is the number of that snake plus one; 0 for any other piece) is bigger, with a stronger light, in the
# color that the snake had. The points of the piece and its place are the same either way.
static func food_style(value: int, dropped_by: int, id: int) -> Dictionary:
	var radius := FOOD_BASE_RADIUS + FOOD_RADIUS_PER_VALUE * minf(float(value), FOOD_VALUE_FOR_BIGGEST)
	if dropped_by <= 0:
		return {"radius": radius, "color": owner_color(id % COLORS.size()), "glow_scale": FOOD_GLOW_SCALE, "glow_alpha": FOOD_GLOW_ALPHA}
	return {"radius": radius * DROPPED_RADIUS_FACTOR, "color": owner_color(dropped_by - 1), "glow_scale": DROPPED_GLOW_SCALE, "glow_alpha": DROPPED_GLOW_ALPHA}


# How high over the center of the head the label of your own name floats, in meters: 2.2 for a new snake, and higher
# as the head grows. `scale` is radius_scale(score).
static func balloon_height(scale: float) -> float:
	return HEAD_BASE_VISUAL_RADIUS * scale + BALLOON_GAP


# How high over the center of the head the name of another snake is drawn, in meters (1.3 for a new snake).
static func name_height(scale: float) -> float:
	return HEAD_BASE_VISUAL_RADIUS * scale + NAME_GAP


# How many screen pixels are one meter: the largest zoom of the two, so that the window never shows more than
# VIEW_WIDTH by VIEW_HEIGHT meters (which is all the server sends to a snake that has not grown), times `scale`, which is
# how much more the server sends to a snake that has (view_scale).
static func zoom_for(viewport_size: Vector2, scale := 1.0) -> float:
	return maxf(viewport_size.x / (VIEW_WIDTH * scale), viewport_size.y / (VIEW_HEIGHT * scale))


# What kind of entity this is. The client is not told, so it looks at what the entity has.
static func kind_of(client: TesseraClient, id: int) -> int:
	if client.get_property(id, "name") != null:
		return KIND_BLIP
	if client.get_property(id, "value") != null:
		return KIND_FOOD
	if client.get_property(id, "heading") != null:
		return KIND_HEAD
	if client.get_property(id, "owner") != null:
		return KIND_SEGMENT
	return KIND_UNKNOWN


# The lines of the leaderboard from the blips ({"owner", "score", "name"}): the highest scores first, the lower owner_id
# first among equals, at most LEADERBOARD_LINES of them.
static func leaderboard_rows(blips: Array) -> Array:
	var sorted := blips.duplicate()
	sorted.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		if a["score"] != b["score"]:
			return a["score"] > b["score"]
		return a["owner"] < b["owner"])
	var rows := []
	for i in mini(sorted.size(), LEADERBOARD_LINES):
		var blip: Dictionary = sorted[i]
		rows.append({
			"place": i + 1,
			"owner": blip["owner"],
			"score": blip["score"],
			"text": display_name(blip["owner"], blip["name"]),
		})
	return rows


# Where a point of the world (x and z) is in a square panel that shows the whole world.
static func minimap_point(world: Vector2, panel_size: Vector2) -> Vector2:
	return (world + Vector2(HALF_SIZE, HALF_SIZE)) / (2.0 * HALF_SIZE) * panel_size


# The name from the file of the client, or "" when there is none or it is not a name.
static func load_name(path: String) -> String:
	var file := ConfigFile.new()
	if file.load(path) != OK:
		return ""
	var text := str(file.get_value("player", "name", ""))
	return text if encode_name(text) >= 0 else ""


# Keeps the name in the file of the client. A text that is not a name is not kept.
static func save_name(path: String, text: String) -> int:
	if encode_name(text) < 0:
		return ERR_INVALID_PARAMETER
	var file := ConfigFile.new()
	file.load(path)  # what else is in the file stays
	file.set_value("player", "name", text)
	return file.save(path)


# How long to wait before attempt number `attempt` (1 is the first try after the connection dropped). The random
# value comes from the caller, from 0 to 1, so that the same arguments always give the same wait.
static func reconnect_delay(attempt: int, random_value: float) -> float:
	var steps := clampi(attempt, 1, 30) - 1
	var base := minf(RECONNECT_FIRST_DELAY * pow(2.0, steps), RECONNECT_MAX_DELAY)
	return base * (1.0 + RECONNECT_JITTER * (2.0 * clampf(random_value, 0.0, 1.0) - 1.0))


# The time a wait ends, in milliseconds, for a wait that starts at now_ms. It is taken after a try returns: connecting
# can block for seconds while a host name is looked up, and that time must not count as part of the wait.
static func retry_deadline(now_ms: int, seconds: float) -> int:
	return now_ms + roundi(seconds * 1000.0)


# True once the wait is over. A negative deadline means that no try is waiting.
static func retry_is_due(deadline_ms: int, now_ms: int) -> bool:
	return deadline_ms >= 0 and now_ms >= deadline_ms


static func retry_seconds_left(deadline_ms: int, now_ms: int) -> float:
	if deadline_ms < 0:
		return 0.0
	return maxi(deadline_ms - now_ms, 0) / 1000.0


# The port in a --port= argument, or -1 if it is not a whole number from 1 to 65535.
static func parse_port(text: String) -> int:
	if not text.is_valid_int():
		return -1
	var value := text.to_int()
	return value if value >= 1 and value <= 65535 else -1


# The first line of the label while the client waits to try again.
static func reconnect_text(seconds_left: float, attempt: int) -> String:
	return "reconnecting in %d s (attempt %d)" % [maxi(ceili(seconds_left), 1), maxi(attempt, 1)]


# True if a connection that ended is worth trying again: it dropped, the player did not ask for it, and the server
# did not refuse it on purpose.
static func wants_reconnect(state: int, left_on_purpose: bool) -> bool:
	return state == TesseraClient.State.DISCONNECTED and not left_on_purpose


# The line of statistics from what the client knows, as a dictionary ({"state", "heads", "segments", "food", "blips",
# "own_head", "name", "fps", and the groups "ping", "smoothing", "prediction" and "playout", which is the one about the
# other heads and is written "heads delay ..."; what is missing counts as 0, and as -1 for the own head). The
# groups are set apart by " | ": --stats prints the line as it is, and the screen puts one group on each line.
static func stats_line(fields: Dictionary) -> String:
	var ping: Dictionary = fields.get("ping", {})
	var smoothing: Dictionary = fields.get("smoothing", {})
	var prediction: Dictionary = fields.get("prediction", {})
	var playout: Dictionary = fields.get("playout", {})
	var ping_text := "ping -- ms (no samples yet)"
	var samples := int(ping.get("samples", 0))
	if samples > 0:
		ping_text = "ping avg %d ms, worst %d ms, lost %d (%d %s)" % [
			roundi(float(ping.get("avg", 0.0))), int(ping.get("worst", 0)), int(ping.get("lost", 0)), samples,
			"sample" if samples == 1 else "samples"]
	var counts := "stats: %s, heads %d, segments %d, food %d, blips %d, own head %d, name %s, fps %d" % [
		str(fields.get("state", "unknown")), int(fields.get("heads", 0)), int(fields.get("segments", 0)),
		int(fields.get("food", 0)), int(fields.get("blips", 0)), int(fields.get("own_head", -1)),
		str(fields.get("name", "")), int(fields.get("fps", 0))]
	var smoothing_text := "smoothing stalls %d, gap_holds %d, resyncs %d, lag %.1f ticks" % [
		int(smoothing.get("stalls", 0)), int(smoothing.get("gap_holds", 0)), int(smoothing.get("resyncs", 0)),
		float(smoothing.get("lag_ticks", 0.0))]
	var prediction_text := "prediction %s, last_error %.3f, angle_error %.3f, reconciliations %d, snaps %d" % [
		str(prediction.get("state", "off")), float(prediction.get("last_error", 0.0)),
		float(prediction.get("last_angle_error", 0.0)), int(prediction.get("reconciliations", 0)),
		int(prediction.get("snaps", 0))]
	var heads_text := "heads delay target %d ticks, lateness %.0f ms, shown %.1f ticks, extrapolating %.1f, stalls %d, rewinds %d" % [
		int(playout.get("target", 0)), float(playout.get("lateness", 0.0)), float(playout.get("shown", 0.0)), float(playout.get("extrapolating", 0.0)),
		int(playout.get("stalls", 0)), int(playout.get("rewinds", 0))]
	return " | ".join([counts, ping_text, smoothing_text, prediction_text, heads_text])


# The group "ping" of the line of statistics, from what the client says about the round trip of the inputs
# (TesseraClient.get_input_round_trip) and from how many inputs the game counted as lost.
static func ping_fields(round_trip: Dictionary, lost: int) -> Dictionary:
	return {
		"samples": int(round_trip.get("samples", 0)),
		"avg": float(round_trip.get("mean_ms", -1.0)),
		"worst": int(round_trip.get("worst_ms", -1.0)),
		"lost": lost}
