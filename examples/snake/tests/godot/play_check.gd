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
				var tracker = main.get("ping")
				var measured: bool = tracker != null and tracker.count() > 0
				var smoothing: Dictionary = main.client.get_interpolation_stats()
				if measured:
					print("ping avg %.1f ms, worst %d ms, lost %d, %d samples, stalls %d, gap_holds %d, resyncs %d" % [tracker.average_ms(), tracker.worst_ms(), tracker.lost, tracker.count(), smoothing["stalls"], smoothing["gap_holds"], smoothing["resyncs"]])
				_check("the client measured a ping", measured, "no tracker or no samples")
				_check("the ping on this machine is under 150 ms and nothing was lost", measured and tracker.average_ms() < 150.0 and tracker.lost == 0, "average %s, lost %s" % [tracker.average_ms() if measured else "none", tracker.lost if measured else "none"])
				var head_score = main.client.get_property(main.own_head, "score") if main.own_head >= 0 else null
				_check("the score that sizes your snake is the one of its head, and the camera looks at the world", head_score != null and main.score_of(main.own_owner) == int(head_score) and main.camera.zoom.x > 0.0, "score_of %s, head %s, zoom %s" % [main.score_of(main.own_owner), head_score, main.camera.zoom])
				_finish()
	return false


func _next_phase() -> void:
	phase += 1
	phase_started = Time.get_ticks_msec()
