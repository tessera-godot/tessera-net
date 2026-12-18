# SPDX-License-Identifier: Apache-2.0
# Plays the snake client against a real server in a headless Godot: connects, tells the server a name and sees it come
# back on the blip, then turns for a few seconds and checks that the prediction followed the server. Run by
# run_snake_godot.py in `play` mode, which starts the server and passes --port=, --turn=right and --name=Ana.
extends SceneTree

const CONNECT_LIMIT_MS := 10000
const SETTLE_LIMIT_MS := 5000
const TURN_MS := 4000
const NAME := "Ana"

var main: Node
var phase := 0
var phase_started := 0
var failures := 0
var last_heading := 0.0
var turned := 0.0  # how far the predicted heading has turned, in radians, without wrapping
var error_sum := 0.0
var error_max := 0.0
var error_count := 0
var previous_head = null  # where the head of your snake was drawn the frame before
var head_step_max := 0.0
var body_gaps := []  # how far the head is from the nearest segment of its own body that is drawn, each frame


func _initialize() -> void:
	main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	phase_started = Time.get_ticks_msec()


func _check(name: String, condition: bool, detail := "") -> void:
	if condition:
		print("OK ", name)
	else:
		failures += 1
		print("FAIL ", name, ": ", detail)


func _finish() -> void:
	print("PLAY PASS" if failures == 0 else "PLAY FAIL: %d" % failures)
	quit(0 if failures == 0 else 1)


func _process(_delta: float) -> bool:
	var elapsed := Time.get_ticks_msec() - phase_started
	match phase:
		0:
			if main.client.get_state() == TesseraClient.State.CONNECTED:
				print("OK connected after %d ms" % elapsed)
				_next_phase()
			elif elapsed > CONNECT_LIMIT_MS:
				_check("connected", false, "still %d after %d ms" % [main.client.get_state(), elapsed])
				_finish()
		1:
			# The head, and the name that went to the server and came back on the blip.
			var shown := ""
			if main.own_blip >= 0:
				shown = SnakeLogic.decode_name(int(main.client.get_property(main.own_blip, "name")))
			if main.own_head >= 0 and shown == NAME and main.client.is_predicting():
				print("OK own head, the name on the blip and the prediction after %d ms" % elapsed)
				last_heading = float(main.client.get_predicted_property(main.own_head, "heading"))
				_next_phase()
			elif elapsed > SETTLE_LIMIT_MS:
				_check("own head, name and prediction", false, "head %d, blip %d, name '%s', predicting %s" % [main.own_head, main.own_blip, shown, main.client.is_predicting()])
				_finish()
		2:
			var heading = main.client.get_predicted_property(main.own_head, "heading") if main.own_head >= 0 else null
			if heading != null:
				turned += wrapf(float(heading) - last_heading, -PI, PI)
				last_heading = float(heading)
			_look_at_the_own_body()
			var error := float(main.client.get_prediction_stats()["last_error"])
			error_sum += error
			error_max = maxf(error_max, error)
			error_count += 1
			if elapsed >= TURN_MS:
				var stats: Dictionary = main.client.get_prediction_stats()
				print("turned %.2f rad, mean error %.3f m, max error %.3f m, snaps %d, over %d frames" % [turned, error_sum / maxf(error_count, 1), error_max, stats["snaps"], error_count])
				_check("the head turned", turned > 5.0, "%.2f rad" % turned)
				_check("the prediction never had to snap", stats["snaps"] == 0, str(stats["snaps"]))
				_check("the prediction stayed close to the server", error_sum / maxf(error_count, 1) < 0.12, "%.3f m" % (error_sum / maxf(error_count, 1)))
				_check("the head is still alive", main.own_head >= 0 and main.state == SnakeLogic.State.ALIVE)
				body_gaps.sort()
				var gap_median: float = body_gaps[body_gaps.size() / 2] if not body_gaps.is_empty() else -1.0
				var gap_max: float = body_gaps.back() if not body_gaps.is_empty() else -1.0
				print("own body: median %.3f m from the head, largest %.3f m, over %d frames; largest step of the drawn head %.3f m" % [gap_median, gap_max, body_gaps.size(), head_step_max])
				_check("the own body is drawn along the head, one segment about 1 m behind it", body_gaps.size() > 30 and gap_median >= 0.85 and gap_median <= 1.15 and gap_max < 1.5, "median %.3f, largest %.3f, %d frames" % [gap_median, gap_max, body_gaps.size()])
				_check("the drawn own head never jumps in a frame", head_step_max < 0.6, "%.3f m" % head_step_max)
				_check("the prediction is corrected with the numbers of this game", is_equal_approx(main.client.smoothing_seconds, main.OWN_CORRECTION_SECONDS) and is_equal_approx(main.client.smoothing_max_seconds, main.OWN_CORRECTION_MAX_SECONDS) and is_equal_approx(main.client.snap_distance, main.OWN_SNAP_DISTANCE), "%s s, %s s, %s m" % [main.client.smoothing_seconds, main.client.smoothing_max_seconds, main.client.snap_distance])
				_check("the statistics have the group of the heads, and the clock of the heads runs", main.stats_text().contains("heads delay target") and main.playout.is_running() and main.playout.display_tick() > 0.0, main.stats_text())
				var framework_delay: Dictionary = main.client.get_interpolation_stats()
				_check("the delay of the others is chosen by the framework between 2 and 8 ticks, and the clock of the heads keeps it", framework_delay["delay_ticks"] == 2 and framework_delay["max_delay_ticks"] == 8 and framework_delay["delay_target_ticks"] >= 2 and framework_delay["delay_target_ticks"] <= 8 and main.head_delay_ticks() == framework_delay["delay_target_ticks"] and main.stats_text().contains("lateness"), "%s, heads %d" % [str(framework_delay), main.head_delay_ticks()])
				var round_trip: Dictionary = main.client.get_input_round_trip()
				var measured: bool = round_trip["samples"] > 0 and main.client.get_confirmed_input_sequence() > 0
				var smoothing: Dictionary = main.client.get_interpolation_stats()
				if measured:
					print("ping avg %.1f ms, worst %d ms, lost %d, %d samples, stalls %d, gap_holds %d, resyncs %d" % [round_trip["mean_ms"], int(round_trip["worst_ms"]), main.inputs_lost, round_trip["samples"], smoothing["stalls"], smoothing["gap_holds"], smoothing["resyncs"]])
				_check("the client measured a ping", measured, "no samples or nothing confirmed")
				_check("the ping on this machine is under 150 ms and nothing was lost", measured and round_trip["mean_ms"] < 150.0 and main.inputs_lost == 0, "average %s, lost %s" % [round_trip["mean_ms"], main.inputs_lost])
				var head_score = main.client.get_property(main.own_head, "score") if main.own_head >= 0 else null
				_check("the score that sizes your snake is the one of its head, and the camera looks at the world", head_score != null and main.score_of(main.own_owner) == int(head_score) and main.camera.zoom.x > 0.0, "score_of %s, head %s, zoom %s" % [main.score_of(main.own_owner), head_score, main.camera.zoom])
				_finish()
	return false


# The head of your snake as it is drawn, and how far it is from the nearest segment of its body that is drawn.
func _look_at_the_own_body() -> void:
	var world = main.get_node_or_null("World")
	if main.own_head < 0 or world == null:
		return
	var head = main.shown_position(main.own_head)
	if head == null:
		return
	if previous_head != null:
		head_step_max = maxf(head_step_max, head.distance_to(previous_head))
	previous_head = head
	var nearest := 1e9
	for i in world.segment_positions.size():
		if world.segment_own[i] == 1:
			nearest = minf(nearest, head.distance_to(world.segment_positions[i]))
	if nearest < 1e8:
		body_gaps.append(nearest)


func _next_phase() -> void:
	phase += 1
	phase_started = Time.get_ticks_msec()
