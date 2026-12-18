# SPDX-License-Identifier: Apache-2.0
# Runs the extension against the example server in a headless Godot. Started by run_godot_e2e.py, which gives the
# port of a running example server, the port of a place where nothing listens, the port of a second example
# server that the script stops when this one prints STOP_SERVER (to see what a client does when its server goes)
# and the port of a third one, started with --players, for the player input checks.
extends SceneTree

const WORLD_SIDE := 200.0
const STEP := 0.01
const LIMIT_MS := 70000
# What the example server does with its entities (server/example/example_game.hpp): 100 of them, each starting at
# InitialPosition(index) and walking at its own speed, 30 ticks a second.
const ENTITY_COUNT := 100
const TICK := 1.0 / 30.0
const MAX_SPEED := 5.0

var port := 0
var dead_port := 0
var doomed_port := 0
var input_port := 0
var failures := 0
var started_ms := 0


func _initialize() -> void:
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--port="):
			port = int(argument.substr(7))
		elif argument.begins_with("--dead_port="):
			dead_port = int(argument.substr(12))
		elif argument.begins_with("--doomed_port="):
			doomed_port = int(argument.substr(14))
		elif argument.begins_with("--input_port="):
			input_port = int(argument.substr(13))
	if port == 0 or dead_port == 0 or doomed_port == 0 or input_port == 0:
		print("FAIL setup: --port, --dead_port, --doomed_port and --input_port are needed")
		quit(2)
		return
	started_ms = Time.get_ticks_msec()
	await run_all()
	if failures == 0:
		print("E2E PASS")
		quit(0)
	else:
		print("E2E FAIL")
		quit(1)


func run_all() -> void:
	check_classes_exist()
	check_misuse_before_connect()
	check_schema_hash()
	check_generated_schema_with_every_kind()
	check_generated_create_makes_a_new_schema_each_time()
	check_schema_errors_name_the_field()
	check_connect_to_bad_arguments()
	var main_client: TesseraClient = await check_connects_and_sees_entities()
	if main_client != null:
		check_values_are_right(main_client)
		check_values_match_the_example_game(main_client)
		await check_converges_with_the_server(main_client)
	await check_signal_poll_inside_signal_is_ignored()
	await check_signal_disconnect_inside_signal_stops_the_rest()
	await check_schema_mismatch_is_rejected()
	await check_several_clients_at_once()
	await check_server_unreachable_is_a_state_not_a_crash()
	check_unresolvable_host()
	check_schema_survives_duplicate_and_save()
	var dropped_client: TesseraClient = await check_server_going_away_removes_entities_then_disconnects()
	await check_the_same_client_returns_after_the_server_restarts(dropped_client)
	await check_works_next_to_godots_own_enet()
	await check_send_input_outside_a_connection()
	var player: TesseraClient = await check_input_moves_the_player_entity()
	if player != null:
		await check_input_stops_when_it_stops_arriving(player)
	await check_two_connections_are_independent()
	await check_out_of_range_and_short_input_is_cut_and_ignored()
	await check_leaving_removes_the_player_entity()
	await check_input_round_trip_is_measured()
	await check_generated_type_constants_match_the_ids_of_the_server()
	check_prediction_api_outside_a_connection()
	await check_prediction_smoothing_max_seconds()
	await check_predicted_value_moves_before_the_server_answers()
	await check_predicted_value_settles_to_the_servers()
	await check_a_wrong_rule_is_corrected()
	await check_a_rule_that_fails_turns_prediction_off_without_crashing()
	await check_a_rule_that_calls_back_into_the_client_is_refused()
	await check_prediction_after_disconnect_is_discarded()
	await check_two_clients_predict_independently()
	await check_the_same_client_connects_again_and_again()
	check_interpolation_api_outside_a_connection()
	await check_adaptive_interpolation()
	await check_interpolated_value_is_between_received_values_and_does_not_jump()
	await check_get_property_still_gives_the_latest_value_and_interpolation_lags_it()
	await check_interpolation_converges_after_the_entity_stops()
	await check_the_own_entity_is_predicted_not_interpolated()
	await check_two_clients_interpolate_independently()
	await check_a_rule_that_calls_interpolation_functions_is_harmless()
	check_demo_reconnect_delay_follows_the_schedule()
	check_demo_reconnect_text_and_decision()
	check_demo_retry_deadline_counts_from_the_end_of_the_try()
	check_demo_port_argument_is_checked()
	await check_demo_reconnects_after_a_drop_and_stops_when_it_should()


func ok(check: String) -> void:
	print("OK ", check)


func fail(check: String, detail: String) -> void:
	failures += 1
	print("FAIL ", check, ": ", detail)


func expect(check: String, condition: bool, detail: String = "") -> bool:
	if condition:
		return true
	fail(check, detail)
	return false


func finish(check: String, before: int) -> void:
	if failures == before:
		ok(check)


# Reads the clients every frame until the condition holds or the time is up.
func pump(clients: Array, condition: Callable, seconds: float) -> bool:
	var deadline := Time.get_ticks_msec() + int(seconds * 1000.0)
	while Time.get_ticks_msec() < deadline:
		if Time.get_ticks_msec() - started_ms > LIMIT_MS + 10000:
			return false
		for client in clients:
			client.poll()
		if condition.call():
			return true
		OS.delay_msec(2)
		await process_frame
	return false


# Written by hand on purpose: the step can be changed, to show a server refusing a schema that is not its own, and it
# has one type, which is what the server started without --players describes. The generated script has the two types
# of the server with players.
func make_schema(step: float = STEP) -> TesseraSchema:
	var schema := TesseraSchema.new()
	schema.add_type(1, [{"name": "position", "kind": "position", "step": step, "range": 2048.0}])
	return schema


func make_client(step: float = STEP) -> TesseraClient:
	var client := TesseraClient.new()
	client.schema = make_schema(step)
	return client


func within_world(position: Vector3) -> bool:
	return (
		position.x >= -STEP - 0.001 and position.x <= WORLD_SIDE + STEP + 0.001
		and position.z >= -STEP - 0.001 and position.z <= WORLD_SIDE + STEP + 0.001
		and absf(position.y) <= STEP + 0.001
	)


func check_classes_exist() -> void:
	var name := "classes_exist"
	var before := failures
	expect(name, ClassDB.class_exists("TesseraClient"), "TesseraClient is missing")
	expect(name, ClassDB.class_exists("TesseraSchema"), "TesseraSchema is missing")
	finish(name, before)


func check_misuse_before_connect() -> void:
	var name := "misuse_before_connect"
	var before := failures
	var client := TesseraClient.new()
	expect(name, client.get_state() == TesseraClient.State.DISCONNECTED, "a new client is not disconnected")
	for _pass in 3:
		client.poll()
		expect(name, client.get_entities().size() == 0, "entities before connecting")
		expect(name, client.get_property(1, "position") == null, "a property before connecting")
		expect(name, client.get_snapshot().is_empty(), "a snapshot before connecting")
		expect(name, client.get_rejection() == "", "a rejection before connecting")
		client.disconnect_from_server()
	expect(name, client.get_state() == TesseraClient.State.DISCONNECTED, "the state changed")
	finish(name, before)


func check_schema_hash() -> void:
	var name := "schema_hash"
	var before := failures
	var schema := ExampleSchema.create()
	expect(name, schema.is_valid(), "the generated schema of the demo is not valid: " + schema.get_error())
	expect(name, schema.get_hash() == ExampleSchema.HASH, "hash %d, the generated script says %d" % [schema.get_hash(), ExampleSchema.HASH])
	expect(name, ExampleSchema.TYPE_ENTITY == 1 and ExampleSchema.TYPE_PLAYER == 2, "the type constants are %d and %d" % [ExampleSchema.TYPE_ENTITY, ExampleSchema.TYPE_PLAYER])
	finish(name, before)


# The script made from the test file with one property of every kind: the tool and the extension have to agree on the
# hash of all six kinds, including an integer over the whole 64 bits and a mask of 40 flags. The hash of that file is
# negative as a signed 64-bit integer, which is the case that is easy to get wrong.
func check_generated_schema_with_every_kind() -> void:
	var name := "generated_schema_with_every_kind"
	var before := failures
	var schema := AllKindsSchema.create()
	expect(name, schema.is_valid(), "the generated schema is not valid: " + schema.get_error())
	expect(name, schema.get_error() == "", "get_error() says: " + schema.get_error())
	expect(name, schema.get_hash() == AllKindsSchema.HASH, "hash %d, the generated script says %d" % [schema.get_hash(), AllKindsSchema.HASH])
	expect(name, AllKindsSchema.HASH < 0, "the hash of this file should be negative, it is %d" % AllKindsSchema.HASH)
	expect(name, AllKindsSchema.TYPE_ALL_KINDS == 1 and AllKindsSchema.TYPE_LAST == 255, "the type constants are %d and %d" % [AllKindsSchema.TYPE_ALL_KINDS, AllKindsSchema.TYPE_LAST])
	finish(name, before)


func check_generated_create_makes_a_new_schema_each_time() -> void:
	var name := "generated_create_makes_a_new_schema_each_time"
	var before := failures
	var first := ExampleSchema.create()
	var second := ExampleSchema.create()
	expect(name, first != second, "create() gave the same object twice")
	expect(name, first.get_hash() == second.get_hash(), "the two schemas have different hashes")
	expect(name, first.add_type(3, [{"name": "on", "kind": "flag"}]) == OK, "a new type was refused: " + first.get_error())
	expect(name, first.get_hash() != ExampleSchema.HASH, "adding a type did not change the hash of that schema")
	expect(name, second.get_hash() == ExampleSchema.HASH, "adding a type to one schema changed the other")
	expect(name, ExampleSchema.create().get_hash() == ExampleSchema.HASH, "create() is not the same after a schema was changed")
	finish(name, before)


func check_schema_errors_name_the_field() -> void:
	var name := "schema_errors_name_the_field"
	var before := failures
	var position := {"name": "position", "kind": "position", "step": 0.01, "range": 2048.0}
	var bad_cases := [
		{"label": "unknown kind", "properties": [{"name": "hp", "kind": "float"}], "needle": "hp"},
		{"label": "step 0", "properties": [{"name": "position", "kind": "position", "step": 0.0, "range": 2048.0}], "needle": "position"},
		{"label": "min above max", "properties": [{"name": "hp", "kind": "integer", "min": 5, "max": 1, "signed": true}], "needle": "hp"},
		{"label": "repeated name", "properties": [position, {"name": "position", "kind": "flag"}], "needle": "position"},
		{"label": "no properties", "properties": [], "needle": "type 1"},
		{"label": "unknown key", "properties": [{"name": "hp", "kind": "integer", "mn": 1}], "needle": "mn"},
		{"label": "integer without max", "properties": [{"name": "hp", "kind": "integer", "min": 0}], "needle": "max"},
		{"label": "integer without min", "properties": [{"name": "hp", "kind": "integer", "max": 9}], "needle": "min"},
		{"label": "integer without both", "properties": [{"name": "hp", "kind": "integer"}], "needle": "hp"},
		{"label": "flag with bits", "properties": [{"name": "alive", "kind": "flag", "bits": 3}], "needle": "bits"},
		{"label": "position with count", "properties": [{"name": "position", "kind": "position", "step": 0.01, "range": 2048.0, "count": 4}], "needle": "count"},
		{"label": "angle with step", "properties": [{"name": "heading", "kind": "angle", "bits": 8, "step": 0.1}], "needle": "step"},
		{"label": "choice with signed", "properties": [{"name": "team", "kind": "choice", "count": 4, "signed": true}], "needle": "signed"},
	]
	for bad in bad_cases:
		var schema := TesseraSchema.new()
		var result: int = schema.add_type(1, bad["properties"])
		expect(name, result == ERR_INVALID_PARAMETER, bad["label"] + ": add_type answered " + str(result))
		expect(name, schema.get_error().contains(bad["needle"]), bad["label"] + ": the message is \"" + schema.get_error() + "\"")
		expect(name, not schema.is_valid(), bad["label"] + ": the schema is valid after a refused type")
	var schema := TesseraSchema.new()
	schema.add_type(1, [{"name": "hp", "kind": "float"}])
	expect(name, schema.add_type(1, [position]) == OK, "a good type is refused after a bad one")
	expect(name, schema.is_valid(), "the schema is not valid after a good type")
	finish(name, before)


func check_connect_to_bad_arguments() -> void:
	var name := "connect_to_bad_arguments"
	var before := failures
	var client := make_client()
	for bad_port in [0, 70000, -5]:
		expect(name, client.connect_to("127.0.0.1", bad_port) == ERR_INVALID_PARAMETER, "port %d was accepted" % bad_port)
		expect(name, client.get_last_error() != "", "no message for port %d" % bad_port)
	var no_schema := TesseraClient.new()
	expect(name, no_schema.connect_to("127.0.0.1", port) == ERR_INVALID_PARAMETER, "connected without a schema")
	expect(name, no_schema.get_last_error() != "", "no message without a schema")
	var empty_schema := TesseraClient.new()
	empty_schema.schema = TesseraSchema.new()
	expect(name, empty_schema.connect_to("127.0.0.1", port) == ERR_INVALID_PARAMETER, "connected with an empty schema")
	finish(name, before)


func check_connects_and_sees_entities() -> TesseraClient:
	var name := "connects_and_sees_entities"
	var before := failures
	var client := make_client()
	var counts := {"connected": 0, "appeared": 0, "removed": 0, "disconnected": 0}
	client.connected.connect(func(): counts["connected"] += 1)
	client.entity_appeared.connect(func(_id): counts["appeared"] += 1)
	client.entity_removed.connect(func(_id): counts["removed"] += 1)
	client.disconnected.connect(func(): counts["disconnected"] += 1)
	expect(name, client.connect_to("127.0.0.1", port) == OK, "connect_to failed: " + client.get_last_error())
	var arrived: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.CONNECTED and client.get_entities().size() == 100, 10.0)
	expect(name, arrived, "state %d with %d entities after 10 s" % [client.get_state(), client.get_entities().size()])
	expect(name, counts["connected"] == 1, "connected was emitted %d times" % counts["connected"])
	expect(name, counts["appeared"] == 100, "entity_appeared was emitted %d times" % counts["appeared"])
	expect(name, counts["removed"] == 0 and counts["disconnected"] == 0, "unexpected removal or disconnect")
	finish(name, before)
	return client if arrived else null


func check_values_are_right(client: TesseraClient) -> void:
	var name := "values_are_right"
	var before := failures
	var entities := client.get_entities()
	for id in entities:
		var position = client.get_property(id, "position")
		if not expect(name, position is Vector3, "the position of %d is %s" % [id, str(position)]):
			break
		if not expect(name, within_world(position), "the position of %d is outside the world: %s" % [id, str(position)]):
			break
	expect(name, client.get_property(entities[0], "nothing") == null, "an unknown property is not null")
	expect(name, client.get_property(12345, "position") == null, "an unknown entity is not null")
	var snapshot := client.get_snapshot()
	expect(name, snapshot.size() == entities.size(), "the snapshot has %d entities, not %d" % [snapshot.size(), entities.size()])
	for id in entities:
		if not expect(name, snapshot.has(id), "the snapshot lacks %d" % id):
			break
		expect(name, snapshot[id]["position"] is Vector3, "the snapshot value is not a Vector3")
	finish(name, before)


func check_converges_with_the_server(client: TesseraClient) -> void:
	# The server is another process, so there is no exact position to compare with: what is checked is that the
	# state arrives and keeps changing while the entities walk. The exact comparison is done in C++.
	var name := "converges_with_the_server"
	var before := failures
	var entities := client.get_entities()
	var first := {}
	for id in entities:
		first[id] = client.get_property(id, "position")
	await pump([client], func(): return false, 2.0)
	var changed := 0
	for id in entities:
		var now = client.get_property(id, "position")
		if now == null:
			fail(name, "entity %d lost its state" % id)
			break
		if not within_world(now):
			fail(name, "entity %d left the world: %s" % [id, str(now)])
			break
		if not now.is_equal_approx(first[id]):
			changed += 1
	expect(name, changed > 0, "no entity moved in 2 s")
	expect(name, client.get_state() == TesseraClient.State.CONNECTED, "the client is no longer connected")
	finish(name, before)
	client.disconnect_from_server()


func check_signal_poll_inside_signal_is_ignored() -> void:
	var name := "signal_poll_inside_signal_is_ignored"
	var before := failures
	var client := make_client()
	var counts := {"connected": 0, "appeared": 0, "appeared_inside_poll": 0}
	client.connected.connect(func():
		counts["connected"] += 1
		# The entities arrive after the connection is made. Reading again from inside this signal, for a while,
		# must not send any of their signals from in here.
		var appeared_before: int = counts["appeared"]
		for _pass in 30:
			client.poll()
			OS.delay_msec(10)
		counts["appeared_inside_poll"] += counts["appeared"] - appeared_before)
	client.entity_appeared.connect(func(_id):
		counts["appeared"] += 1
		client.poll())
	client.connect_to("127.0.0.1", port)
	var arrived: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.CONNECTED and client.get_entities().size() == 100, 10.0)
	expect(name, arrived, "the client did not get its entities")
	expect(name, counts["connected"] == 1, "connected was emitted %d times" % counts["connected"])
	expect(name, counts["appeared"] == 100, "entity_appeared was emitted %d times" % counts["appeared"])
	expect(name, counts["appeared_inside_poll"] == 0, "poll() inside a signal sent %d signals" % counts["appeared_inside_poll"])
	client.disconnect_from_server()
	finish(name, before)


func check_signal_disconnect_inside_signal_stops_the_rest() -> void:
	var name := "signal_disconnect_inside_signal_stops_the_rest"
	var before := failures
	var client := make_client()
	var counts := {"appeared": 0, "disconnected": 0}
	client.entity_appeared.connect(func(_id):
		counts["appeared"] += 1
		if counts["appeared"] == 1:
			client.disconnect_from_server())
	client.disconnected.connect(func(): counts["disconnected"] += 1)
	client.connect_to("127.0.0.1", port)
	await pump([client], func(): return counts["appeared"] > 0, 10.0)
	await pump([client], func(): return false, 0.5)
	expect(name, counts["appeared"] == 1, "entity_appeared was emitted %d times" % counts["appeared"])
	expect(name, client.get_state() == TesseraClient.State.DISCONNECTED, "the client is not disconnected")
	expect(name, counts["disconnected"] == 0, "disconnected was emitted for a call the script made")
	expect(name, client.get_entities().size() == 0, "the client still has entities")
	finish(name, before)


func check_schema_mismatch_is_rejected() -> void:
	var name := "schema_mismatch_is_rejected"
	var before := failures
	var client := make_client(0.02)
	var reasons := []
	client.rejected.connect(func(reason): reasons.append(reason))
	client.connect_to("127.0.0.1", port)
	var rejected: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.REJECTED, 10.0)
	expect(name, rejected, "the client was not rejected")
	expect(name, reasons.size() == 1, "rejected was emitted %d times" % reasons.size())
	if reasons.size() == 1:
		expect(name, reasons[0].contains("schema"), "the reason does not talk about the schema: " + reasons[0])
		expect(name, client.get_rejection() == reasons[0], "get_rejection() differs from the signal")
	expect(name, client.get_entities().size() == 0, "a rejected client has entities")
	client.disconnect_from_server()
	finish(name, before)


func check_several_clients_at_once() -> void:
	var name := "several_clients_at_once"
	var before := failures
	var a := make_client()
	var b := make_client()
	var c := make_client()
	for client in [a, b, c]:
		client.connect_to("127.0.0.1", port)
	var ready: bool = await pump([a, b, c], func(): return a.get_entities().size() == 100 and b.get_entities().size() == 100 and c.get_entities().size() == 100, 10.0)
	expect(name, ready, "the three clients did not get their entities")
	# Let go of them in another order than they were made, without disconnecting: the extension has to do it.
	b = null
	await pump([a, c], func(): return false, 0.3)
	var before_c = c.get_property(c.get_entities()[0], "position")
	a = null
	await pump([c], func(): return false, 1.0)
	var after_c = c.get_property(c.get_entities()[0], "position")
	expect(name, c.get_state() == TesseraClient.State.CONNECTED, "the last client lost its connection")
	expect(name, before_c != null and after_c != null and not before_c.is_equal_approx(after_c), "the last client stopped receiving")
	c = null
	finish(name, before)


func check_server_unreachable_is_a_state_not_a_crash() -> void:
	var name := "server_unreachable_is_a_state_not_a_crash"
	var before := failures
	var client := make_client()
	var counts := {"disconnected": 0}
	client.disconnected.connect(func(): counts["disconnected"] += 1)
	expect(name, client.connect_to("127.0.0.1", dead_port) == OK, "connect_to failed: " + client.get_last_error())
	var gone: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.DISCONNECTED, 10.0)
	expect(name, gone, "the state is still %d after 10 s" % client.get_state())
	expect(name, counts["disconnected"] == 1, "disconnected was emitted %d times" % counts["disconnected"])
	finish(name, before)


# A name that cannot be resolved: connect_to answers with an error at once (the lookup blocks until the system
# gives up), the client stays disconnected and no signal is sent, because nothing was ever connected.
func check_unresolvable_host() -> void:
	var name := "unresolvable_host"
	var before := failures
	var client := make_client()
	var signals := {"count": 0}
	client.disconnected.connect(func(): signals["count"] += 1)
	client.rejected.connect(func(_reason): signals["count"] += 1)
	var result: int = client.connect_to("host.invalid", 7777)
	expect(name, result == ERR_INVALID_PARAMETER, "connect_to answered %d" % result)
	expect(name, client.get_last_error().contains("host.invalid"), "the message is \"" + client.get_last_error() + "\"")
	expect(name, client.get_state() == TesseraClient.State.DISCONNECTED, "the state is %d" % client.get_state())
	for _pass in 5:
		client.poll()
		OS.delay_msec(10)
	expect(name, signals["count"] == 0, "%d signals were sent" % signals["count"])
	finish(name, before)



# The example game's own pseudo-random numbers (a 32-bit hash of the entity's index), written again here.
func example_unit(index: int, which: int) -> float:
	var mask := 0xFFFFFFFF
	var h: int = ((index * 4 + which + 1) * 0x9E3779B9) & mask
	h = h ^ (h >> 16)
	h = (h * 0x85EBCA6B) & mask
	h = h ^ (h >> 13)
	h = (h * 0xC2B2AE35) & mask
	h = h ^ (h >> 16)
	return float(h >> 8) / 16777216.0


# Plays the example game again on this side (start positions, speeds, bouncing on the edges of the square), one
# tick at a time, and finds the tick where it best agrees with what the client holds. A swapped axis, a wrong scale
# or a wrong step cannot agree with it at any tick.
func check_values_match_the_example_game(client: TesseraClient) -> void:
	var name := "values_match_the_example_game"
	var before := failures
	var snapshot := client.get_snapshot()
	expect(name, snapshot.size() == ENTITY_COUNT, "the snapshot has %d entities" % snapshot.size())
	var seen_x := PackedFloat64Array()
	var seen_z := PackedFloat64Array()
	seen_x.resize(ENTITY_COUNT)
	seen_z.resize(ENTITY_COUNT)
	for id in snapshot:
		var index: int = (id >> 16) & 0xFFFFFFF  # the index field of an entity id
		if not expect(name, index < ENTITY_COUNT, "entity %d has index %d" % [id, index]):
			return
		var position: Vector3 = snapshot[id]["position"]
		seen_x[index] = position.x
		seen_z[index] = position.z
		expect(name, absf(position.y) < 0.001, "the height of entity %d is %f, the example keeps it at 0" % [index, position.y])
	var x := PackedFloat64Array()
	var z := PackedFloat64Array()
	var vx := PackedFloat64Array()
	var vz := PackedFloat64Array()
	for index in ENTITY_COUNT:
		x.append(example_unit(index, 0) * WORLD_SIDE)
		z.append(example_unit(index, 1) * WORLD_SIDE)
		vx.append((example_unit(index, 2) * 2.0 - 1.0) * MAX_SPEED)
		vz.append((example_unit(index, 3) * 2.0 - 1.0) * MAX_SPEED)
	var best_error := INF
	var best_tick := -1
	for tick in 2400:
		var worst := 0.0
		for index in ENTITY_COUNT:
			worst = maxf(worst, maxf(absf(x[index] - seen_x[index]), absf(z[index] - seen_z[index])))
		if worst < best_error:
			best_error = worst
			best_tick = tick
		for index in ENTITY_COUNT:
			x[index] += vx[index] * TICK
			z[index] += vz[index] * TICK
			if x[index] < 0.0 or x[index] > WORLD_SIDE:
				vx[index] = -vx[index]
				x[index] = clampf(x[index], 0.0, WORLD_SIDE)
			if z[index] < 0.0 or z[index] > WORLD_SIDE:
				vz[index] = -vz[index]
				z[index] = clampf(z[index], 0.0, WORLD_SIDE)
	print("INFO best agreement with the example game: tick %d, largest difference %f m" % [best_tick, best_error])
	# A tick of walking is at most 5 / 30 = 0.17 m; the entities are not all read at the same tick.
	expect(name, best_error < 0.5, "the largest difference to the example game is %f m (best at tick %d)" % [best_error, best_tick])
	finish(name, before)


func check_schema_survives_duplicate_and_save() -> void:
	var name := "schema_survives_duplicate_and_save"
	var before := failures
	var schema := TesseraSchema.new()
	schema.add_type(1, [{"name": "position", "kind": "position", "step": STEP, "range": 2048.0}])
	schema.add_type(2, [{"name": "hp", "kind": "integer", "min": -5, "max": 100, "signed": true}, {"name": "alive", "kind": "flag"}])
	var hash := schema.get_hash()
	expect(name, hash != 0, "the schema has no hash")
	var copy: TesseraSchema = schema.duplicate()
	expect(name, copy.is_valid(), "the copy is not valid: " + copy.get_error())
	expect(name, copy.get_hash() == hash, "the copy has hash %d, not %d" % [copy.get_hash(), hash])
	var path := "res://roundtrip_schema.tres"
	expect(name, ResourceSaver.save(schema, path) == OK, "the schema was not saved")
	var loaded = ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE)
	expect(name, loaded is TesseraSchema, "the saved file did not load as a TesseraSchema")
	if loaded is TesseraSchema:
		expect(name, loaded.is_valid(), "the loaded schema is not valid: " + loaded.get_error())
		expect(name, loaded.get_hash() == hash, "the loaded schema has hash %d, not %d" % [loaded.get_hash(), hash])
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
	# The copy is its own: adding to it does not change the original.
	copy.add_type(3, [{"name": "on", "kind": "flag"}])
	expect(name, schema.get_hash() == hash, "the original changed when its copy did")
	finish(name, before)


# A second example server (own port) is stopped by the test script when it sees STOP_SERVER: the client has to
# drop every entity it knew, one signal each, and then say that it is disconnected, once.
func check_server_going_away_removes_entities_then_disconnects() -> TesseraClient:
	var name := "server_going_away_removes_entities_then_disconnects"
	var before := failures
	var client := make_client()
	var events := []
	var removed := {}
	client.entity_removed.connect(func(id):
		events.append("removed")
		removed[id] = true)
	client.disconnected.connect(func(): events.append("disconnected"))
	expect(name, client.connect_to("127.0.0.1", doomed_port) == OK, "connect_to failed: " + client.get_last_error())
	var arrived: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.CONNECTED and client.get_entities().size() == ENTITY_COUNT, 10.0)
	expect(name, arrived, "the client did not get its entities")
	var known := client.get_entities()
	print("STOP_SERVER")
	var gone: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.DISCONNECTED, 15.0)
	expect(name, gone, "the client is still in state %d" % client.get_state())
	expect(name, events.count("removed") == ENTITY_COUNT, "entity_removed was emitted %d times" % events.count("removed"))
	expect(name, events.count("disconnected") == 1, "disconnected was emitted %d times" % events.count("disconnected"))
	expect(name, events.size() == ENTITY_COUNT + 1 and events.back() == "disconnected", "disconnected did not come last")
	var every_one := true
	for id in known:
		every_one = every_one and removed.has(id)
	expect(name, every_one, "some entity was not reported as removed")
	expect(name, client.get_entities().size() == 0, "the client still has entities")
	expect(name, client.send_input(PackedByteArray([1, 2])) == 0, "send_input answered something after the server went away")
	expect(name, client.get_connection_id() == -1, "a connection id after the server went away")
	finish(name, before)
	return client


# Godot has its own ENet, and so does the extension. They live in one process here: a host of Godot's own talks to
# another host of Godot's own while the extension's client talks to the example server.
func check_works_next_to_godots_own_enet() -> void:
	var name := "works_next_to_godots_own_enet"
	var before := failures
	var listener := ENetConnection.new()
	expect(name, listener.create_host_bound("127.0.0.1", 0, 4) == OK, "the listening host was not created")
	var listen_port := listener.get_local_port()
	var visitor := ENetConnection.new()
	expect(name, visitor.create_host(1) == OK, "the connecting host was not created")
	var peer := visitor.connect_to_host("127.0.0.1", listen_port)
	expect(name, peer != null, "no peer for the connection")
	var client := make_client()
	expect(name, client.connect_to("127.0.0.1", port) == OK, "connect_to failed: " + client.get_last_error())
	var godot_connected := {"listener": false, "visitor": false}
	var done: bool = await pump([client], func():
		var heard: Array = listener.service(0)
		if heard[0] == ENetConnection.EVENT_CONNECT:
			godot_connected["listener"] = true
		heard = visitor.service(0)
		if heard[0] == ENetConnection.EVENT_CONNECT:
			godot_connected["visitor"] = true
		return godot_connected["listener"] and godot_connected["visitor"] and client.get_state() == TesseraClient.State.CONNECTED and client.get_entities().size() == ENTITY_COUNT, 10.0)
	expect(name, godot_connected["listener"] and godot_connected["visitor"], "Godot's own ENet hosts did not connect to each other")
	expect(name, done, "the client did not get its entities next to Godot's ENet")
	var first = client.get_property(client.get_entities()[0], "position")
	await pump([client], func(): return false, 0.5)
	var later = client.get_property(client.get_entities()[0], "position")
	expect(name, first != null and later != null and not first.is_equal_approx(later), "the client stopped receiving")
	peer.peer_disconnect_now()
	listener.destroy()
	visitor.destroy()
	client.disconnect_from_server()
	finish(name, before)


# ---- Player input ---------------------------------------------------------------------------------------------
# The third example server runs with --players: it makes one entity for each connected player (type 2, with a
# position and the owner's connection id) and moves it with the two input bytes it gets (the axes along x and z,
# -127 to 127). It moves at 8 m/s at the most and stops half a second after the last input. A player starts at
# (100 + 2 * (id % 16), 100).

func make_player_client() -> TesseraClient:
	var client := TesseraClient.new()
	client.schema = ExampleSchema.create()
	return client


# The entity of the player this client is (the one whose owner is the client's connection id), or -1.
func find_own_entity(client: TesseraClient) -> int:
	return find_entity_of(client, client.get_connection_id())


# The entity of the player with this connection id, or -1.
func find_entity_of(client: TesseraClient, connection_id: int) -> int:
	if connection_id < 0:
		return -1
	for id in client.get_entities():
		var owner = client.get_property(id, "owner")
		if owner != null and owner == connection_id:
			return id
	return -1


# Connects a new client to the player server and waits until it is connected and holds its own entity.
func join_as_player() -> TesseraClient:
	var client := make_player_client()
	if not expect("join_as_player", client.connect_to("127.0.0.1", input_port) == OK, "connect_to failed: " + client.get_last_error()):
		return null
	var ready: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.CONNECTED and find_own_entity(client) != -1, 10.0)
	if not expect("join_as_player", ready, "state %d, own entity %d" % [client.get_state(), find_own_entity(client)]):
		return null
	return client


# The constants of the generated script are the type numbers the server uses. The type of an entity is in its id: the
# layout is shard 12 | type 8 | index 28 | generation 16 (core/include/tessera/net/entity_id.hpp), so the type is in
# bits 44 to 51. Only this check reads it; if the layout changes, it fails on purpose.
func check_generated_type_constants_match_the_ids_of_the_server() -> void:
	var name := "generated_type_constants_match_the_ids_of_the_server"
	var before := failures
	var client := make_player_client()
	if not expect(name, client.connect_to("127.0.0.1", input_port) == OK, "connect_to failed: " + client.get_last_error()):
		return
	var ready: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.CONNECTED and find_own_entity(client) != -1, 10.0)
	if expect(name, ready, "state %d, own entity %d" % [client.get_state(), find_own_entity(client)]):
		var own := find_own_entity(client)
		var own_type := (own >> 44) & 0xFF
		expect(name, own_type == ExampleSchema.TYPE_PLAYER, "the entity of the player has type %d, TYPE_PLAYER is %d" % [own_type, ExampleSchema.TYPE_PLAYER])
		var plain := -1
		for id in client.get_entities():
			if client.get_property(id, "owner") == null:
				plain = id
				break
		if expect(name, plain != -1, "the server has no entity without an owner"):
			var plain_type := (plain >> 44) & 0xFF
			expect(name, plain_type == ExampleSchema.TYPE_ENTITY, "an entity without an owner has type %d, TYPE_ENTITY is %d" % [plain_type, ExampleSchema.TYPE_ENTITY])
	client.disconnect_from_server()
	finish(name, before)


func spawn_of(connection_id: int) -> Vector3:
	return Vector3(100.0 + 2.0 * (connection_id % 16), 0.0, 100.0)


func position_of(client: TesseraClient, entity: int) -> Vector3:
	var position = client.get_property(entity, "position")
	return position if position is Vector3 else Vector3(INF, INF, INF)


# Sends the same input once every 8 ms for `seconds`, reading the clients meanwhile, and checks that the
# sequence numbers counted 1, 2, 3, ... without a gap.
func drive(clients: Array, inputs: Array, seconds: float, check: String) -> void:
	var last := []
	for _client in clients:
		last.append(0)
	var deadline := Time.get_ticks_msec() + int(seconds * 1000.0)
	while Time.get_ticks_msec() < deadline:
		for index in clients.size():
			var sequence: int = clients[index].send_input(inputs[index])
			if sequence != last[index] + 1 and last[index] != 0:
				fail(check, "the sequence went from %d to %d" % [last[index], sequence])
			if sequence == 0:
				fail(check, "send_input returned 0 on a connected client")
			last[index] = sequence
			clients[index].poll()
		OS.delay_msec(8)
		await process_frame


func check_send_input_outside_a_connection() -> void:
	var name := "send_input_outside_a_connection"
	var before := failures
	var client := make_player_client()
	for _pass in 3:
		expect(name, client.send_input(PackedByteArray()) == 0, "an empty input before connecting")
		expect(name, client.send_input(PackedByteArray([1, 2])) == 0, "an input before connecting")
		expect(name, client.get_connection_id() == -1, "a connection id before connecting")
		client.poll()
	# A connected client: the answer is a sequence number, also from inside a signal; after leaving it is 0 again.
	var connected := make_client()
	var inside := {"sequence": -1}
	connected.connected.connect(func(): inside["sequence"] = connected.send_input(PackedByteArray([1, 2])))
	expect(name, connected.connect_to("127.0.0.1", port) == OK, "connect_to failed: " + connected.get_last_error())
	var arrived: bool = await pump([connected], func(): return connected.get_state() == TesseraClient.State.CONNECTED, 10.0)
	expect(name, arrived, "the client did not connect")
	expect(name, inside["sequence"] == 1, "send_input from inside the connected signal answered %d" % inside["sequence"])
	expect(name, connected.get_connection_id() >= 0, "no connection id once connected")
	expect(name, connected.send_input(PackedByteArray([3, 4])) == 2, "the second input is not number 2")
	connected.disconnect_from_server()
	expect(name, connected.send_input(PackedByteArray([1, 2])) == 0, "an input after disconnect_from_server")
	expect(name, connected.get_connection_id() == -1, "a connection id after disconnect_from_server")
	# A client that was refused.
	var refused := make_client(0.02)
	refused.connect_to("127.0.0.1", port)
	var rejected: bool = await pump([refused], func(): return refused.get_state() == TesseraClient.State.REJECTED, 10.0)
	expect(name, rejected, "the client was not rejected")
	expect(name, refused.send_input(PackedByteArray([1, 2])) == 0, "an input after being rejected")
	expect(name, refused.get_connection_id() == -1, "a connection id after being rejected")
	finish(name, before)


# Returns the client, still connected, for the next check.
func check_input_moves_the_player_entity() -> TesseraClient:
	var name := "input_moves_the_player_entity"
	var before := failures
	var client: TesseraClient = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return null
	var own := find_own_entity(client)
	var start := position_of(client, own)
	var spawn := spawn_of(client.get_connection_id())
	expect(name, absf(start.x - spawn.x) <= 0.02 and absf(start.z - spawn.z) <= 0.02, "the player starts at %s, not at %s" % [str(start), str(spawn)])
	var started := Time.get_ticks_msec()
	var last := 0
	var moved := false
	while Time.get_ticks_msec() - started < 6000:
		var sequence := client.send_input(PackedByteArray([127, 0]))
		expect(name, sequence == last + 1, "the sequence went from %d to %d" % [last, sequence])
		last = sequence
		client.poll()
		OS.delay_msec(8)
		await process_frame
		if position_of(client, own).x >= start.x + 3.0:
			moved = true
			break
	var elapsed := (Time.get_ticks_msec() - started) / 1000.0
	var end := position_of(client, own)
	expect(name, moved, "the player did not move 3 m in 6 s (it is at %s)" % str(end))
	expect(name, absf(end.z - start.z) <= 0.05, "z changed by %f" % (end.z - start.z))
	expect(name, end.x - start.x <= 8.0 * elapsed + 1.0, "it moved %f m in %f s, faster than 8 m/s" % [end.x - start.x, elapsed])
	finish(name, before)
	return client


func check_input_stops_when_it_stops_arriving(client: TesseraClient) -> void:
	var name := "input_stops_when_it_stops_arriving"
	var before := failures
	var own := find_own_entity(client)
	await pump([client], func(): return false, 1.0)
	var stopped := position_of(client, own)
	await pump([client], func(): return false, 0.5)
	var later := position_of(client, own)
	expect(name, stopped.distance_to(later) <= 0.02, "the player kept moving: %s then %s" % [str(stopped), str(later)])
	expect(name, client.get_state() == TesseraClient.State.CONNECTED, "the client is no longer connected")
	finish(name, before)
	client.disconnect_from_server()


func check_two_connections_are_independent() -> void:
	var name := "two_connections_are_independent"
	var before := failures
	var a: TesseraClient = await join_as_player()
	var b: TesseraClient = await join_as_player()
	if a == null or b == null:
		fail(name, "could not join the player server twice")
		return
	var a_id := a.get_connection_id()
	var b_id := b.get_connection_id()
	expect(name, a_id != b_id, "both clients have connection id %d" % a_id)
	var both_see_both: bool = await pump([a, b], func(): return find_entity_of(a, b_id) != -1 and find_entity_of(b, a_id) != -1, 10.0)
	expect(name, both_see_both, "each client does not see the other's player")
	var a_start := position_of(a, find_own_entity(a))
	var b_start := position_of(b, find_own_entity(b))
	await drive([a, b], [PackedByteArray([127, 0]), PackedByteArray([0, 127])], 1.5, name)
	await pump([a, b], func(): return false, 1.5) # both stop, and the last positions arrive
	var a_end := position_of(a, find_own_entity(a))
	var b_end := position_of(b, find_own_entity(b))
	expect(name, a_end.x - a_start.x > 2.0, "A did not move along x: %s to %s" % [str(a_start), str(a_end)])
	expect(name, b_end.z - b_start.z > 2.0, "B did not move along z: %s to %s" % [str(b_start), str(b_end)])
	expect(name, absf(a_end.z - a_start.z) <= 0.05, "A's z changed because of B: %s to %s" % [str(a_start), str(a_end)])
	expect(name, absf(b_end.x - b_start.x) <= 0.05, "B's x changed because of A: %s to %s" % [str(b_start), str(b_end)])
	var a_seen_by_b := position_of(b, find_entity_of(b, a_id))
	var b_seen_by_a := position_of(a, find_entity_of(a, b_id))
	expect(name, a_end.distance_to(a_seen_by_b) <= 0.5, "B sees A at %s, A is at %s" % [str(a_seen_by_b), str(a_end)])
	expect(name, b_end.distance_to(b_seen_by_a) <= 0.5, "A sees B at %s, B is at %s" % [str(b_seen_by_a), str(b_end)])
	a.disconnect_from_server()
	b.disconnect_from_server()
	finish(name, before)


func check_out_of_range_and_short_input_is_cut_and_ignored() -> void:
	var name := "out_of_range_and_short_input_is_cut_and_ignored"
	var before := failures
	var client: TesseraClient = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	var own := find_own_entity(client)
	# The byte 128 is -128 to the server. Whatever the server does with it, the player must walk along -x and
	# no faster than the speed limit. (That -128 itself is clipped is pinned by the C++ test
	# an_axis_outside_minus_127_to_127_is_clipped; the speed cap here would hold either way.)
	var start := position_of(client, own)
	var started := Time.get_ticks_msec()
	await drive([client], [PackedByteArray([128, 0])], 1.0, name)
	await pump([client], func(): return false, 0.3)
	var elapsed := (Time.get_ticks_msec() - started) / 1000.0
	var end := position_of(client, own)
	expect(name, start.x - end.x > 2.0, "128 did not move the player along -x: %s to %s" % [str(start), str(end)])
	expect(name, start.x - end.x <= 8.0 * elapsed + 1.0, "128 moved the player %f m in %f s" % [start.x - end.x, elapsed])
	# Both axes at full: the diagonal is no faster than a straight line.
	await pump([client], func(): return false, 1.0)
	start = position_of(client, own)
	started = Time.get_ticks_msec()
	await drive([client], [PackedByteArray([127, 127])], 1.0, name)
	await pump([client], func(): return false, 0.3)
	elapsed = (Time.get_ticks_msec() - started) / 1000.0
	end = position_of(client, own)
	var plane := Vector2(end.x - start.x, end.z - start.z)
	expect(name, plane.x > 1.0 and plane.y > 1.0, "the diagonal did not move the player along both axes: %s" % str(plane))
	expect(name, plane.length() <= 8.0 * elapsed + 1.0, "the diagonal moved the player %f m in %f s" % [plane.length(), elapsed])
	# An input of one byte is ignored.
	await pump([client], func(): return false, 1.0)
	start = position_of(client, own)
	await drive([client], [PackedByteArray([127])], 1.0, name)
	await pump([client], func(): return false, 0.3)
	end = position_of(client, own)
	expect(name, start.distance_to(end) <= 0.02, "an input of one byte moved the player: %s to %s" % [str(start), str(end)])
	# An input larger than 16 bytes is refused on this side.
	var too_big := PackedByteArray()
	too_big.resize(17)
	expect(name, client.send_input(too_big) == 0, "an input of 17 bytes was sent")
	client.disconnect_from_server()
	finish(name, before)


func check_leaving_removes_the_player_entity() -> void:
	var name := "leaving_removes_the_player_entity"
	var before := failures
	var a: TesseraClient = await join_as_player()
	var b: TesseraClient = await join_as_player()
	if a == null or b == null:
		fail(name, "could not join the player server twice")
		return
	var removed := {}
	b.entity_removed.connect(func(id): removed[id] = true)
	var a_id := a.get_connection_id()
	var seen: bool = await pump([a, b], func(): return find_entity_of(b, a_id) != -1, 10.0)
	expect(name, seen, "B does not see A's player")
	var a_entity := find_entity_of(b, a_id)
	a.disconnect_from_server()
	var told: bool = await pump([b], func(): return removed.has(a_entity), 3.0)
	expect(name, told, "B was not told that A's player is gone")
	expect(name, find_entity_of(b, a_id) == -1, "B still has A's player")
	b.disconnect_from_server()
	finish(name, before)


# The confirmed input and the round trip of the inputs: nothing before any input, numbers while inputs go, the silence
# of an input that waits (the clock is the one of Godot), and nothing again after leaving.
func check_input_round_trip_is_measured() -> void:
	var name := "input_round_trip_is_measured"
	var before := failures
	var client: TesseraClient = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	if not expect(name, client.has_method("get_input_round_trip") and client.has_method("get_confirmed_input_sequence"), "the client has no get_input_round_trip or get_confirmed_input_sequence"):
		client.disconnect_from_server()
		return
	var empty: Dictionary = client.get_input_round_trip()
	expect(name, client.get_confirmed_input_sequence() == 0, "confirmed %d before any input" % client.get_confirmed_input_sequence())
	expect(name, typeof(client.get_confirmed_input_sequence()) == TYPE_INT, "the sequence is not an int")
	expect(name, empty.get("samples", -1) == 0 and empty.get("mean_ms", 0.0) == -1.0 and empty.get("silent_ms", -1) == 0, "before any input: " + str(empty))
	expect(name, typeof(empty.get("samples")) == TYPE_INT and typeof(empty.get("silent_ms")) == TYPE_INT, "samples and silent_ms are not ints")
	for key in ["mean_ms", "worst_ms", "last_ms"]:
		expect(name, typeof(empty.get(key)) == TYPE_FLOAT, key + " is not a float")
	var last := 0
	var deadline := Time.get_ticks_msec() + 1500
	while Time.get_ticks_msec() < deadline:
		last = client.send_input(PackedByteArray([127, 0]))
		client.poll()
		OS.delay_msec(8)
		await process_frame
	var measured: Dictionary = client.get_input_round_trip()
	var confirmed: int = client.get_confirmed_input_sequence()
	expect(name, confirmed > 0 and confirmed <= last, "confirmed %d of %d sent" % [confirmed, last])
	expect(name, measured["samples"] >= 10, "samples %s" % str(measured["samples"]))
	expect(name, measured["mean_ms"] >= 0.0 and measured["mean_ms"] <= 1000.0, "mean_ms %s" % str(measured["mean_ms"]))
	expect(name, measured["worst_ms"] >= measured["mean_ms"], "worst %s below mean %s" % [str(measured["worst_ms"]), str(measured["mean_ms"])])
	expect(name, measured["last_ms"] >= 0.0, "last_ms %s" % str(measured["last_ms"]))
	expect(name, measured["silent_ms"] < 500, "silent_ms %s while inputs were going" % str(measured["silent_ms"]))
	# Let everything that waits be confirmed, then send one input and do not read for 300 ms of real time.
	await pump([client], func(): return client.get_input_round_trip()["silent_ms"] == 0, 3.0)
	expect(name, client.send_input(PackedByteArray([0, 0])) > 0, "the input was refused")
	OS.delay_msec(300)
	var silent: int = client.get_input_round_trip()["silent_ms"]
	expect(name, silent >= 250 and silent < 2000, "silent_ms %d after 300 ms" % silent)
	client.disconnect_from_server()
	expect(name, client.get_confirmed_input_sequence() == 0 and client.get_input_round_trip()["samples"] == 0, "numbers after leaving: %d, %s" % [client.get_confirmed_input_sequence(), str(client.get_input_round_trip())])
	finish(name, before)


# ---- Prediction -------------------------------------------------------------------------------------------
# The rule of the example server in GDScript: two bytes, the axes along x and z (-127 to 127), the speed 8 m/s,
# the world from 0 to 200. `speed_scale` makes a rule that does not agree with the server's.

func make_rule(speed_scale: float = 1.0) -> Callable:
	return func(state: Dictionary, input: PackedByteArray, dt: float) -> Dictionary:
		if input.size() < 2:
			return state
		var position: Vector3 = state["position"]
		var dx := maxi(input.decode_s8(0), -127) / 127.0
		var dz := maxi(input.decode_s8(1), -127) / 127.0
		var length := sqrt(dx * dx + dz * dz)
		if length == 0.0:
			return state
		if length > 1.0:
			dx /= length
			dz /= length
		position.x = clampf(position.x + dx * 8.0 * speed_scale * dt, 0.0, WORLD_SIDE)
		position.z = clampf(position.z + dz * 8.0 * speed_scale * dt, 0.0, WORLD_SIDE)
		return {"position": position}


# Sends one input for each tick of the server (30 a second), the way a game should, for `seconds`, reading the
# clients meanwhile.
func drive_per_tick(clients: Array, inputs: Array, seconds: float) -> void:
	var start := Time.get_ticks_msec()
	var deadline := start + int(seconds * 1000.0)
	var sent := 0
	while Time.get_ticks_msec() < deadline:
		var due := int((Time.get_ticks_msec() - start) / (TICK * 1000.0)) + 1
		while sent < due:
			for index in clients.size():
				clients[index].send_input(inputs[index])
			sent += 1
		for client in clients:
			client.poll()
		OS.delay_msec(2)
		await process_frame


# Sets the prediction of the client's own entity with `rule` and sends zeros until it starts (a state of the
# server has to arrive after it is set). False if it does not.
func start_prediction(client: TesseraClient, rule: Callable, check: String) -> bool:
	var result := client.set_prediction(find_own_entity(client), PackedStringArray(["position"]), rule)
	if not expect(check, result == OK, "set_prediction failed: " + client.get_last_error()):
		return false
	var started := Time.get_ticks_msec()
	while not client.is_predicting() and Time.get_ticks_msec() - started < 5000:
		await drive_per_tick([client], [PackedByteArray([0, 0])], 0.1)
	return expect(check, client.is_predicting(), "the prediction did not start: %s" % str(client.get_prediction_stats()))


func check_prediction_api_outside_a_connection() -> void:
	var name := "prediction_api_outside_a_connection"
	var before := failures
	var client := make_player_client()
	for _pass in 3:
		expect(name, client.set_prediction(0, PackedStringArray(["position"]), make_rule()) == ERR_INVALID_PARAMETER, "entity 0")
		expect(name, client.get_last_error() != "", "no reason for entity 0")
		expect(name, client.set_prediction(1, PackedStringArray(["nope"]), make_rule()) == ERR_INVALID_PARAMETER, "unknown property")
		expect(name, client.get_last_error() != "", "no reason for an unknown property")
		expect(name, client.set_prediction(1, PackedStringArray(["position"]), Callable()) == ERR_INVALID_PARAMETER, "invalid Callable")
		expect(name, client.get_last_error() != "", "no reason for an invalid Callable")
		expect(name, not client.is_predicting(), "predicting without a connection")
		expect(name, client.get_predicted_property(1, "position") == null, "a predicted value without a connection")
		client.clear_prediction()
		expect(name, client.get_prediction_stats()["state"] == "off", "stats: %s" % str(client.get_prediction_stats()))
		client.poll()
	expect(name, client.smoothing_seconds == 0.1 and client.snap_distance == 2.0, "defaults")
	client.smoothing_seconds = 0.25
	client.snap_distance = 3.0
	expect(name, client.smoothing_seconds == 0.25 and client.snap_distance == 3.0, "settings did not stick")
	client.smoothing_seconds = 6.0
	client.snap_distance = 0.0
	expect(name, client.smoothing_seconds == 0.25 and client.snap_distance == 3.0, "settings outside the range were taken")
	expect(name, client.get_last_error() != "", "no reason for a setting outside the range")
	finish(name, before)

# A rule that agrees with the server, except that an input whose first byte is 100 also moves x by half a meter:
# the server never does, so it is an error of half a meter that appears once the input is confirmed.
func make_rule_with_a_jump() -> Callable:
	var base := make_rule()
	return func(state: Dictionary, input: PackedByteArray, dt: float) -> Dictionary:
		var result: Dictionary = base.call(state, input, dt)
		if input.size() >= 2 and input[0] == 100:
			var position: Vector3 = result["position"]
			position.x += 0.5
			result["position"] = position
		return result


func check_prediction_smoothing_max_seconds() -> void:
	var name := "prediction_smoothing_max_seconds"
	var before := failures
	var client := make_player_client()
	# The names are looked for first, so that a build without them fails this check and does not stop the script.
	var stats: Dictionary = client.get_prediction_stats()
	if not expect(name, "smoothing_max_seconds" in client and stats.has("last_angle_error"), "the property or the statistic is missing: %s" % str(stats)):
		return
	expect(name, client.smoothing_max_seconds == 0.0, "the default is %s" % str(client.smoothing_max_seconds))
	expect(name, typeof(stats["last_angle_error"]) == TYPE_FLOAT and stats["last_angle_error"] == 0.0, "last_angle_error without a prediction: %s" % str(stats))
	client.smoothing_max_seconds = 0.1 # the same as the smoothing time of 0.1 is allowed
	expect(name, client.smoothing_max_seconds == 0.1 and client.get_last_error() == "", "a longest time equal to the smoothing time was refused: %s" % client.get_last_error())
	client.smoothing_max_seconds = 0.5
	expect(name, client.smoothing_max_seconds == 0.5 and client.get_last_error() == "", "0.5 was not taken: %s" % client.get_last_error())
	client.smoothing_seconds = 0.5 # the same as the longest time is allowed
	expect(name, client.smoothing_seconds == 0.5 and client.get_last_error() == "", "a smoothing time equal to the longest time was refused: %s" % client.get_last_error())
	client.smoothing_seconds = 0.1
	expect(name, client.smoothing_seconds == 0.1 and client.get_last_error() == "", "0.1 was not taken back: %s" % client.get_last_error())
	client.smoothing_max_seconds = 0.05 # under the smoothing time of 0.1
	expect(name, client.smoothing_max_seconds == 0.5 and client.get_last_error() != "", "a longest time under the smoothing time was taken")
	client.smoothing_max_seconds = 6.0
	expect(name, client.smoothing_max_seconds == 0.5 and client.get_last_error() != "", "a longest time over 5 seconds was taken")
	client.smoothing_seconds = 0.6 # over the longest time
	expect(name, client.smoothing_seconds == 0.1 and client.get_last_error() != "", "a smoothing time over the longest time was taken")
	client.smoothing_max_seconds = 0.0 # 0 is "the same as the smoothing time"
	expect(name, client.smoothing_max_seconds == 0.0 and client.get_last_error() == "", "0 was not taken: %s" % client.get_last_error())
	client.smoothing_seconds = 0.6
	expect(name, client.smoothing_seconds == 0.6 and client.get_last_error() == "", "0.6 was not taken: %s" % client.get_last_error())
	# With the prediction running, against the server: the longest time is the one that takes effect.
	client = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	var own := find_own_entity(client)
	client.smoothing_seconds = 0.0
	client.smoothing_max_seconds = 4.0
	expect(name, client.smoothing_seconds == 0.0 and client.smoothing_max_seconds == 4.0, "settings before the prediction: %s" % client.get_last_error())
	if await start_prediction(client, make_rule_with_a_jump(), name):
		expect(name, client.smoothing_max_seconds == 4.0, "the longest time changed when the prediction started")
		client.smoothing_seconds = 5.0 # over the longest time, with the prediction running
		expect(name, client.smoothing_seconds == 0.0 and client.get_last_error() != "", "a smoothing time over the longest time was taken while predicting")
		client.send_input(PackedByteArray([100, 0]))
		await drive_per_tick([client], [PackedByteArray([0, 0])], 0.4)
		# Half a meter off takes 4 x 0.5 / 2 = 1 second to fade: not over yet. Without the longest time it would be.
		var shown: Vector3 = client.get_predicted_property(own, "position")
		var server: Vector3 = client.get_property(own, "position")
		expect(name, shown.distance_to(server) > 0.1, "the correction was already over: shown %s, server %s" % [str(shown), str(server)])
		await drive_per_tick([client], [PackedByteArray([0, 0])], 1.3)
		shown = client.get_predicted_property(own, "position")
		server = client.get_property(own, "position")
		expect(name, shown.distance_to(server) <= 0.02, "shown %s, server %s" % [str(shown), str(server)])
		stats = client.get_prediction_stats()
		expect(name, stats["last_angle_error"] >= 0.0 and stats["last_angle_error"] < 3.2, "last_angle_error: %s" % str(stats))
		expect(name, stats["snaps"] == 0, "stats: %s" % str(stats))
	client.disconnect_from_server()
	finish(name, before)


func check_predicted_value_moves_before_the_server_answers() -> void:
	var name := "predicted_value_moves_before_the_server_answers"
	var before := failures
	var client: TesseraClient = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	var own := find_own_entity(client)
	if await start_prediction(client, make_rule(), name):
		var shown_before: Vector3 = client.get_predicted_property(own, "position")
		var server_before: Vector3 = client.get_property(own, "position")
		client.send_input(PackedByteArray([127, 0])) # and no poll: nothing has been heard from the server
		var shown_after: Vector3 = client.get_predicted_property(own, "position")
		var server_after: Vector3 = client.get_property(own, "position")
		expect(name, absf((shown_after.x - shown_before.x) - 8.0 / 30.0) <= 0.01, "the shown x moved %f, not one step (0.2667)" % (shown_after.x - shown_before.x))
		expect(name, absf(shown_after.z - shown_before.z) <= 0.01, "the shown z moved")
		expect(name, server_after == server_before, "get_property changed without a poll")
		expect(name, client.get_predicted_property(own, "owner") == client.get_property(own, "owner"), "a property that is not predicted differs")
	client.disconnect_from_server()
	finish(name, before)


func check_predicted_value_settles_to_the_servers() -> void:
	var name := "predicted_value_settles_to_the_servers"
	var before := failures
	var client: TesseraClient = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	var own := find_own_entity(client)
	if await start_prediction(client, make_rule(), name):
		var start := position_of(client, own)
		await drive_per_tick([client], [PackedByteArray([127, 0])], 1.0)
		await drive_per_tick([client], [PackedByteArray([0, 0])], 1.5)
		var shown: Vector3 = client.get_predicted_property(own, "position")
		var server: Vector3 = client.get_property(own, "position")
		var stats: Dictionary = client.get_prediction_stats()
		expect(name, server.x - start.x > 3.0, "the player did not move: %s to %s" % [str(start), str(server)])
		expect(name, shown.distance_to(server) <= 0.02, "shown %s, server %s" % [str(shown), str(server)])
		expect(name, stats["last_error"] <= 0.05, "the last error was %f" % stats["last_error"])
		expect(name, stats["state"] == "active" and stats["reconciliations"] > 10, "stats: %s" % str(stats))
	client.disconnect_from_server()
	finish(name, before)


func check_a_wrong_rule_is_corrected() -> void:
	var name := "a_wrong_rule_is_corrected"
	var before := failures
	# A rule that is half again as fast: the errors are small and slide away.
	var client: TesseraClient = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	var own := find_own_entity(client)
	if await start_prediction(client, make_rule(1.5), name):
		await drive_per_tick([client], [PackedByteArray([127, 0])], 1.0)
		await drive_per_tick([client], [PackedByteArray([0, 0])], 1.5)
		var shown: Vector3 = client.get_predicted_property(own, "position")
		var server: Vector3 = client.get_property(own, "position")
		var stats: Dictionary = client.get_prediction_stats()
		expect(name, shown.distance_to(server) <= 0.02, "shown %s, server %s" % [str(shown), str(server)])
		expect(name, stats["snaps"] == 0, "stats: %s" % str(stats))
	client.disconnect_from_server()
	# A rule twelve times as fast: every correction is more than the snap distance, and the shown value jumps.
	client = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	own = find_own_entity(client)
	if await start_prediction(client, make_rule(12.0), name):
		await drive_per_tick([client], [PackedByteArray([127, 0])], 1.0)
		await drive_per_tick([client], [PackedByteArray([0, 0])], 1.5)
		var shown: Vector3 = client.get_predicted_property(own, "position")
		var server: Vector3 = client.get_property(own, "position")
		var stats: Dictionary = client.get_prediction_stats()
		expect(name, stats["snaps"] > 0, "stats: %s" % str(stats))
		expect(name, shown.distance_to(server) <= 0.02, "shown %s, server %s" % [str(shown), str(server)])
	client.disconnect_from_server()
	finish(name, before)


func check_a_rule_that_fails_turns_prediction_off_without_crashing() -> void:
	var name := "a_rule_that_fails_turns_prediction_off_without_crashing"
	var before := failures
	var rules := {
		"returns null": func(_state, _input, _dt): pass,
		"returns an int": func(_state, _input, _dt): return 5,
		"a float where a Vector3 is needed": func(_state, _input, _dt): return {"position": 1.5},
	}
	for label in rules:
		var client: TesseraClient = await join_as_player()
		if client == null:
			fail(name, "could not join the player server")
			return
		var own := find_own_entity(client)
		var result := client.set_prediction(own, PackedStringArray(["position"]), rules[label])
		expect(name, result == OK, "%s: set_prediction failed: %s" % [label, client.get_last_error()])
		await drive_per_tick([client], [PackedByteArray([127, 0])], 0.8)
		var stats: Dictionary = client.get_prediction_stats()
		expect(name, not client.is_predicting(), "%s: still predicting" % label)
		expect(name, stats["state"] == "failed" and stats["rule_failures"] == 1, "%s: stats %s" % [label, str(stats)])
		expect(name, client.get_predicted_property(own, "position") == client.get_property(own, "position"), "%s: the value is not the server's" % label)
		expect(name, client.get_state() == TesseraClient.State.CONNECTED, "%s: the client is not connected" % label)
		# Setting a good rule again starts over.
		if await start_prediction(client, make_rule(), name):
			expect(name, client.get_prediction_stats()["rule_failures"] == 0, "%s: the failure count was kept" % label)
		client.disconnect_from_server()
	finish(name, before)


# A rule that calls back into the client it belongs to, which a rule must not do. Each call is refused with
# a reason in get_last_error(), and the client and its prediction carry on.
func make_calling_back_rule(client: TesseraClient, which: String, seen: Dictionary) -> Callable:
	var base := make_rule()
	return func(state: Dictionary, input: PackedByteArray, dt: float) -> Dictionary:
		seen["calls"] += 1
		match which:
			"clear_prediction":
				client.clear_prediction()
			"send_input":
				seen["sent"] = client.send_input(PackedByteArray([1, 2]))
			"poll":
				client.poll()
			"disconnect_from_server":
				client.disconnect_from_server()
			"connect_to":
				seen["result"] = client.connect_to("127.0.0.1", input_port)
		if client.get_last_error() != "":
			seen["error"] = client.get_last_error()
		return base.call(state, input, dt)


func check_a_rule_that_calls_back_into_the_client_is_refused() -> void:
	var name := "a_rule_that_calls_back_into_the_client_is_refused"
	var before := failures
	var client: TesseraClient = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	for which in ["clear_prediction", "send_input", "poll", "disconnect_from_server", "connect_to"]:
		var seen := {"calls": 0, "sent": -1, "result": -1, "error": ""}
		if not await start_prediction(client, make_calling_back_rule(client, which, seen), name):
			break
		await drive_per_tick([client], [PackedByteArray([127, 0])], 0.4)
		expect(name, seen["calls"] > 0, "%s: the rule did not run" % which)
		expect(name, seen["error"] != "", "%s: no reason in get_last_error()" % which)
		if which == "send_input":
			expect(name, seen["sent"] == 0, "send_input from the rule gave %s, not 0" % str(seen["sent"]))
		if which == "connect_to":
			expect(name, seen["result"] != OK, "connect_to from the rule worked")
		expect(name, client.is_predicting(), "%s: the prediction stopped: %s" % [which, str(client.get_prediction_stats())])
		expect(name, client.get_prediction_stats()["rule_failures"] == 0, "%s: the rule failed" % which)
		expect(name, client.get_state() == TesseraClient.State.CONNECTED, "%s: the client left the server" % which)
		client.clear_prediction() # outside the rule it works
		expect(name, client.get_prediction_stats()["state"] == "off", "%s: clear_prediction did nothing outside the rule" % which)
	client.disconnect_from_server()
	finish(name, before)


func check_prediction_after_disconnect_is_discarded() -> void:
	var name := "prediction_after_disconnect_is_discarded"
	var before := failures
	var client: TesseraClient = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	var old_entity := find_own_entity(client)
	if await start_prediction(client, make_rule(), name):
		client.disconnect_from_server()
		expect(name, not client.is_predicting(), "still predicting after disconnect_from_server")
		expect(name, client.get_predicted_property(old_entity, "position") == null, "a value after disconnect_from_server")
		expect(name, client.get_prediction_stats()["state"] == "off", "stats: %s" % str(client.get_prediction_stats()))
		expect(name, client.send_input(PackedByteArray([1, 2])) == 0, "an input was sent after disconnect")
		# A new connection starts clean, and the prediction is set again with the new id.
		expect(name, client.connect_to("127.0.0.1", input_port) == OK, "connect_to failed: " + client.get_last_error())
		var ready: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.CONNECTED and find_own_entity(client) != -1, 10.0)
		expect(name, ready, "did not connect again")
		expect(name, not client.is_predicting(), "predicting before it was set again")
		if ready:
			await start_prediction(client, make_rule(), name)
	client.disconnect_from_server()
	finish(name, before)


func check_two_clients_predict_independently() -> void:
	var name := "two_clients_predict_independently"
	var before := failures
	var a: TesseraClient = await join_as_player()
	var b: TesseraClient = await join_as_player()
	if a == null or b == null:
		fail(name, "could not join the player server twice")
		return
	var a_entity := find_own_entity(a)
	var b_entity := find_own_entity(b)
	var a_ready: bool = await start_prediction(a, make_rule(1.0), name)
	var b_ready: bool = await start_prediction(b, make_rule(0.5), name)
	if a_ready and b_ready:
		var a_before: Vector3 = a.get_predicted_property(a_entity, "position")
		var b_before: Vector3 = b.get_predicted_property(b_entity, "position")
		a.send_input(PackedByteArray([127, 0]))
		b.send_input(PackedByteArray([127, 0]))
		var a_after: Vector3 = a.get_predicted_property(a_entity, "position")
		var b_after: Vector3 = b.get_predicted_property(b_entity, "position")
		expect(name, absf((a_after.x - a_before.x) - 8.0 / 30.0) <= 0.01, "A moved %f" % (a_after.x - a_before.x))
		expect(name, absf((b_after.x - b_before.x) - 4.0 / 30.0) <= 0.01, "B moved %f" % (b_after.x - b_before.x))
		# Each one reads the other's entity as plain data.
		expect(name, a.get_predicted_property(b_entity, "position") == a.get_property(b_entity, "position"), "A's value for B is predicted")
	a.disconnect_from_server()
	b.disconnect_from_server()
	finish(name, before)


# ----- interpolation of the other entities -----

# Two players on the player server: A, which the checks drive, and B, which watches it. Returns [a, b, entity],
# where entity is A's entity as B knows it, or an empty array if they could not be set up.
func join_pair(check: String) -> Array:
	var a: TesseraClient = await join_as_player()
	var b: TesseraClient = await join_as_player()
	if a == null or b == null:
		fail(check, "could not join the player server twice")
		return []
	var seen: bool = await pump([a, b], func(): return find_entity_of(b, a.get_connection_id()) != -1, 5.0)
	if not expect(check, seen, "B does not see the entity of A"):
		return []
	return [a, b, find_entity_of(b, a.get_connection_id())]


# Sends one input of `driver` for each tick of the server for `seconds`, reading `driver` and the `others`
# every frame and calling `sample` after each.
func drive_and_sample(driver: TesseraClient, input: PackedByteArray, others: Array, seconds: float, sample: Callable) -> void:
	var start := Time.get_ticks_msec()
	var deadline := start + int(seconds * 1000.0)
	var sent := 0
	while Time.get_ticks_msec() < deadline:
		var due := int((Time.get_ticks_msec() - start) / (TICK * 1000.0)) + 1
		while sent < due:
			driver.send_input(input)
			sent += 1
		driver.poll()
		for client in others:
			client.poll()
		sample.call()
		OS.delay_msec(2)
		await process_frame


func check_interpolation_api_outside_a_connection() -> void:
	var name := "interpolation_api_outside_a_connection"
	var before := failures
	var client := make_player_client()
	for _pass in 3:
		expect(name, client.get_interpolated_property(1, "position") == null, "a value without a connection")
		expect(name, not client.is_interpolating(), "interpolating without a connection")
		expect(name, client.get_interpolation_stats()["state"] == "off", "stats: %s" % str(client.get_interpolation_stats()))
		client.clear_interpolation()
		client.poll()
	expect(name, client.set_interpolation(31, 2.5) == ERR_INVALID_PARAMETER, "a delay of 31 was taken")
	expect(name, client.get_last_error() != "", "no reason for a delay of 31")
	expect(name, client.set_interpolation(2, 0.0) == ERR_INVALID_PARAMETER, "a snap distance of 0 was taken")
	expect(name, client.get_last_error() != "", "no reason for a snap distance of 0")
	expect(name, client.set_interpolation(-1, 2.5) == ERR_INVALID_PARAMETER, "a negative delay was taken")
	expect(name, client.get_last_error() != "", "no reason for a negative delay")
	expect(name, client.get_interpolation_stats()["state"] == "off", "a refused call changed the state")
	expect(name, client.set_interpolation(2, 2.5) == OK, "set_interpolation failed: " + client.get_last_error())
	expect(name, client.get_interpolation_stats()["state"] == "waiting", "stats: %s" % str(client.get_interpolation_stats()))
	expect(name, not client.is_interpolating(), "interpolating before a buffer arrived")
	client.clear_interpolation()
	expect(name, client.get_interpolation_stats()["state"] == "off", "clear_interpolation did not turn it off")
	# With no arguments it sets the defaults.
	expect(name, client.set_interpolation() == OK, "set_interpolation() failed: " + client.get_last_error())
	var stats: Dictionary = client.get_interpolation_stats()
	expect(name, stats["delay_ticks"] == 2 and stats["snap_distance"] == 2.5, "defaults: %s" % str(stats))
	finish(name, before)


func check_adaptive_interpolation() -> void:
	var name := "adaptive_interpolation"
	var before := failures
	var client := make_player_client()
	var keys: Dictionary = client.get_interpolation_stats()
	expect(name, keys.has("max_delay_ticks") and keys.has("delay_target_ticks") and keys.has("lateness_ms") and keys.has("delay_changes"), "stats: %s" % str(keys))
	# A longest delay below the delay, above 30 or negative is refused with a reason, and nothing is set.
	for longest in [1, 31, -1]:
		expect(name, client.set_interpolation(2, 2.5, longest) == ERR_INVALID_PARAMETER, "a longest delay of %d was taken" % longest)
		expect(name, client.get_last_error() != "", "no reason for a longest delay of %d" % longest)
		expect(name, client.get_interpolation_stats()["state"] == "off", "a refused call changed the state")
	# With no third argument the delay is fixed.
	expect(name, client.set_interpolation() == OK, "set_interpolation() failed: " + client.get_last_error())
	var stats: Dictionary = client.get_interpolation_stats()
	expect(name, typeof(stats["max_delay_ticks"]) == TYPE_INT and stats["max_delay_ticks"] == 0, "max_delay_ticks: %s" % str(stats))
	expect(name, stats["delay_target_ticks"] == 2 and typeof(stats["lateness_ms"]) == TYPE_FLOAT and stats["lateness_ms"] == 0.0 and stats["delay_changes"] == 0, "stats: %s" % str(stats))
	expect(name, client.set_interpolation(2, 2.5, 8) == OK, "set_interpolation(2, 2.5, 8) failed: " + client.get_last_error())
	stats = client.get_interpolation_stats()
	expect(name, stats["max_delay_ticks"] == 8 and stats["delay_target_ticks"] == 2, "stats: %s" % str(stats))

	# Watching another player for a while: the delay stays between the two limits.
	var pair: Array = await join_pair(name)
	if pair.is_empty():
		return
	var a: TesseraClient = pair[0]
	var b: TesseraClient = pair[1]
	expect(name, b.set_interpolation(2, 2.5, 8) == OK, "set_interpolation failed: " + b.get_last_error())
	await drive_and_sample(a, PackedByteArray([127, 0]), [b], 2.0, func(): pass)
	stats = b.get_interpolation_stats()
	expect(name, stats["state"] == "running" and stats["delay_target_ticks"] >= 2 and stats["delay_target_ticks"] <= 8, "stats: %s" % str(stats))
	expect(name, stats["lateness_ms"] >= 0.0 and stats["lateness_ms"] < 1000.0 and stats["delay_changes"] >= 0, "stats: %s" % str(stats))
	# A longest delay equal to the delay is allowed: the delay does not move.
	expect(name, b.set_interpolation(2, 2.5, 2) == OK, "set_interpolation(2, 2.5, 2) failed: " + b.get_last_error())
	await drive_and_sample(a, PackedByteArray([127, 0]), [b], 1.0, func(): pass)
	stats = b.get_interpolation_stats()
	expect(name, stats["delay_target_ticks"] == 2 and stats["delay_changes"] == 0, "stats: %s" % str(stats))
	a.disconnect_from_server()
	b.disconnect_from_server()
	finish(name, before)


func check_interpolated_value_is_between_received_values_and_does_not_jump() -> void:
	var name := "interpolated_value_is_between_received_values_and_does_not_jump"
	var before := failures
	var pair: Array = await join_pair(name)
	if pair.is_empty():
		return
	var a: TesseraClient = pair[0]
	var b: TesseraClient = pair[1]
	var entity: int = pair[2]
	expect(name, b.set_interpolation(2, 2.5) == OK, "set_interpolation failed: " + b.get_last_error())
	var raw := []
	var shown := []
	await drive_and_sample(a, PackedByteArray([127, 0]), [b], 1.5, func():
		var latest = b.get_property(entity, "position")
		var smooth = b.get_interpolated_property(entity, "position")
		if latest is Vector3 and smooth is Vector3 and b.is_interpolating():
			raw.append(latest.x)
			shown.append(smooth.x)
	)
	expect(name, shown.size() > 50, "only %d samples" % shown.size())
	if shown.size() > 50:
		var low: float = raw.min()
		var high: float = raw.max()
		var biggest_raw := 0.0
		var biggest_shown := 0.0
		var went_back := false
		for index in shown.size():
			if shown[index] < low - 0.0001 or shown[index] > high + 0.0001:
				fail(name, "a shown value %f is outside what was received (%f to %f)" % [shown[index], low, high])
				break
			if index > 0:
				biggest_raw = maxf(biggest_raw, absf(raw[index] - raw[index - 1]))
				biggest_shown = maxf(biggest_shown, absf(shown[index] - shown[index - 1]))
				went_back = went_back or shown[index] < shown[index - 1] - 0.0001
		expect(name, not went_back, "the shown value went back")
		expect(name, biggest_raw > 0.2, "get_property did not step (%f)" % biggest_raw)
		expect(name, biggest_shown < biggest_raw * 0.9, "the shown value stepped %f as get_property did (%f)" % [biggest_shown, biggest_raw])
		expect(name, shown.back() > shown[0] + 3.0, "the entity did not move")
	a.disconnect_from_server()
	b.disconnect_from_server()
	finish(name, before)


func check_get_property_still_gives_the_latest_value_and_interpolation_lags_it() -> void:
	var name := "get_property_still_gives_the_latest_value_and_interpolation_lags_it"
	var before := failures
	var pair: Array = await join_pair(name)
	if pair.is_empty():
		return
	var a: TesseraClient = pair[0]
	var b: TesseraClient = pair[1]
	var entity: int = pair[2]
	expect(name, b.set_interpolation(2, 2.5) == OK, "set_interpolation failed: " + b.get_last_error())
	# A lambda keeps its own copy of a number it uses, so what it counts goes in a Dictionary.
	var seen := {"frames": 0, "lag": 0.0, "ahead": 0}
	var started := Time.get_ticks_msec()
	await drive_and_sample(a, PackedByteArray([127, 0]), [b], 1.8, func():
		if Time.get_ticks_msec() - started < 800:
			return
		var latest = b.get_property(entity, "position")
		var smooth = b.get_interpolated_property(entity, "position")
		if latest is Vector3 and smooth is Vector3:
			seen["frames"] += 1
			seen["lag"] += latest.x - smooth.x
			if smooth.x > latest.x + 0.000001:
				seen["ahead"] += 1
	)
	var frames: int = seen["frames"]
	expect(name, frames > 30, "only %d samples" % frames)
	expect(name, seen["ahead"] == 0, "the interpolated value was ahead of get_property on %d frames" % seen["ahead"])
	expect(name, frames > 0 and seen["lag"] / frames > 0.1, "the interpolated value did not lag (mean %f m)" % (seen["lag"] / maxf(frames, 1)))
	a.disconnect_from_server()
	b.disconnect_from_server()
	finish(name, before)


func check_interpolation_converges_after_the_entity_stops() -> void:
	var name := "interpolation_converges_after_the_entity_stops"
	var before := failures
	var pair: Array = await join_pair(name)
	if pair.is_empty():
		return
	var a: TesseraClient = pair[0]
	var b: TesseraClient = pair[1]
	var entity: int = pair[2]
	expect(name, b.set_interpolation(2, 2.5) == OK, "set_interpolation failed: " + b.get_last_error())
	await drive_and_sample(a, PackedByteArray([127, 0]), [b], 0.8, func(): pass)
	await drive_and_sample(a, PackedByteArray([0, 0]), [b], 1.3, func(): pass)
	var latest = b.get_property(entity, "position")
	var smooth = b.get_interpolated_property(entity, "position")
	expect(name, latest is Vector3 and smooth is Vector3, "no values")
	if latest is Vector3 and smooth is Vector3:
		expect(name, absf(latest.x - smooth.x) <= 0.001 and absf(latest.z - smooth.z) <= 0.001, "shown %s, latest %s" % [str(smooth), str(latest)])
	var stats: Dictionary = b.get_interpolation_stats()
	expect(name, stats["state"] == "running" and stats["lag_ticks"] <= 2.5, "stats: %s" % str(stats))
	a.disconnect_from_server()
	b.disconnect_from_server()
	finish(name, before)


func check_the_own_entity_is_predicted_not_interpolated() -> void:
	var name := "the_own_entity_is_predicted_not_interpolated"
	var before := failures
	var client: TesseraClient = await join_as_player()
	if client == null:
		fail(name, "could not join the player server")
		return
	var own := find_own_entity(client)
	expect(name, client.set_interpolation(2, 2.5) == OK, "set_interpolation failed: " + client.get_last_error())
	if await start_prediction(client, make_rule(), name):
		await drive_per_tick([client], [PackedByteArray([127, 0])], 0.6)
		client.send_input(PackedByteArray([127, 0])) # the prediction is a step ahead of the server now
		var predicted: Vector3 = client.get_predicted_property(own, "position")
		var interpolated: Vector3 = client.get_interpolated_property(own, "position")
		var latest: Vector3 = client.get_property(own, "position")
		expect(name, interpolated == predicted, "interpolated %s, predicted %s" % [str(interpolated), str(predicted)])
		expect(name, predicted.x > latest.x + 0.01, "the prediction is not ahead of the server (%s, %s)" % [str(predicted), str(latest)])
		# Without the prediction the entity is one of the others, and is shown in the past while it moves.
		client.clear_prediction()
		var lagged := false
		var shown_ahead := false
		var started := Time.get_ticks_msec()
		while Time.get_ticks_msec() - started < 800:
			client.send_input(PackedByteArray([127, 0]))
			client.poll()
			var smooth = client.get_interpolated_property(own, "position")
			var server = client.get_property(own, "position")
			if smooth is Vector3 and server is Vector3:
				lagged = lagged or server.x - smooth.x > 0.05
				shown_ahead = shown_ahead or smooth.x > server.x + 0.000001
			OS.delay_msec(8)
			await process_frame
		expect(name, lagged, "after clear_prediction the entity was not shown in the past")
		expect(name, not shown_ahead, "the interpolated value was ahead of the server")
	client.disconnect_from_server()
	finish(name, before)


func check_two_clients_interpolate_independently() -> void:
	var name := "two_clients_interpolate_independently"
	var before := failures
	var pair: Array = await join_pair(name)
	if pair.is_empty():
		return
	var a: TesseraClient = pair[0]
	var near: TesseraClient = pair[1]
	var far: TesseraClient = await join_as_player()
	if far == null:
		fail(name, "could not join the player server")
		return
	var seen: bool = await pump([a, far], func(): return find_entity_of(far, a.get_connection_id()) != -1, 5.0)
	expect(name, seen, "the third client does not see the entity of A")
	var near_entity: int = pair[2]
	var far_entity := find_entity_of(far, a.get_connection_id())
	expect(name, near.set_interpolation(2, 2.5) == OK and far.set_interpolation(6, 2.5) == OK, "set_interpolation failed")
	var samples := {"frames": 0, "gap": 0.0}
	await drive_and_sample(a, PackedByteArray([127, 0]), [near, far], 1.6, func():
		var near_shown = near.get_interpolated_property(near_entity, "position")
		var far_shown = far.get_interpolated_property(far_entity, "position")
		if near_shown is Vector3 and far_shown is Vector3 and near.is_interpolating() and far.is_interpolating():
			samples["frames"] += 1
			samples["gap"] += near_shown.x - far_shown.x
	)
	var frames: int = samples["frames"]
	expect(name, near.get_interpolation_stats()["delay_ticks"] == 2 and far.get_interpolation_stats()["delay_ticks"] == 6, "the delays are not each one's own")
	expect(name, frames > 30 and samples["gap"] / frames > 0.02, "the two did not show different times (mean gap %f m over %d frames)" % [samples["gap"] / maxf(frames, 1), frames])
	await drive_and_sample(a, PackedByteArray([0, 0]), [near, far], 1.2, func(): pass)
	for client in [near, far]:
		var entity := find_entity_of(client, a.get_connection_id())
		var latest = client.get_property(entity, "position")
		var smooth = client.get_interpolated_property(entity, "position")
		if latest is Vector3 and smooth is Vector3:
			expect(name, absf(latest.x - smooth.x) <= 0.001, "one of them did not converge: shown %s, latest %s" % [str(smooth), str(latest)])
		else:
			fail(name, "no values after the entity stopped")
	a.disconnect_from_server()
	near.disconnect_from_server()
	far.disconnect_from_server()
	finish(name, before)


# A prediction rule that calls the interpolation functions of its own client. They do not call back into the
# game, so they are not refused (unlike send_input, poll and the others).
func check_a_rule_that_calls_interpolation_functions_is_harmless() -> void:
	var name := "a_rule_that_calls_interpolation_functions_is_harmless"
	var before := failures
	var pair: Array = await join_pair(name)
	if pair.is_empty():
		return
	var a: TesseraClient = pair[0]
	var b: TesseraClient = pair[1]
	var own := find_own_entity(a)
	var seen := {"calls": 0, "refused": 0, "set": [], "value": null, "is": null}
	var base := make_rule()
	var rule := func(state: Dictionary, input: PackedByteArray, dt: float) -> Dictionary:
		seen["calls"] += 1
		var result: int = a.set_interpolation(3, 2.5)
		seen["set"].append(result)
		if result == ERR_BUSY:
			seen["refused"] += 1
		seen["value"] = a.get_interpolated_property(own, "position")
		seen["is"] = a.is_interpolating()
		a.clear_interpolation()
		a.set_interpolation(2, 2.5)
		return base.call(state, input, dt)
	if await start_prediction(a, rule, name):
		await drive_and_sample(a, PackedByteArray([127, 0]), [b], 0.6, func(): pass)
		expect(name, seen["calls"] > 0, "the rule did not run")
		expect(name, seen["refused"] == 0, "set_interpolation was refused inside the rule")
		expect(name, seen["set"].all(func(result): return result == OK), "results: %s" % str(seen["set"]))
		expect(name, seen["is"] != null and seen["value"] != null, "the other calls did not answer inside the rule")
		expect(name, a.is_predicting(), "the prediction stopped: %s" % str(a.get_prediction_stats()))
		expect(name, a.get_prediction_stats()["rule_failures"] == 0, "the rule failed")
		expect(name, a.get_state() == TesseraClient.State.CONNECTED, "the client left the server")
		expect(name, a.get_interpolation_stats()["delay_ticks"] == 2, "stats: %s" % str(a.get_interpolation_stats()))
	a.disconnect_from_server()
	b.disconnect_from_server()
	finish(name, before)


# ----- the reconnect policy of the demo -----
# The demo script (examples/godot-client-demo/main.gd) is copied into the test project as demo_main.gd. Only its
# static functions are called here; the script is never made into a node.

func demo_script() -> GDScript:
	var script = load("res://demo_main.gd")
	return script if script is GDScript else null


# True if the script has all of these functions. Calling one that is missing stops the whole check with a script
# error but does not count as a failure, so this is asked first.
func has_functions(script: GDScript, names: Array) -> bool:
	var found := []
	for method in script.get_script_method_list():
		found.append(method["name"])
	for wanted in names:
		if not found.has(wanted):
			return false
	return true


func check_demo_reconnect_delay_follows_the_schedule() -> void:
	var name := "demo_reconnect_delay_follows_the_schedule"
	var before := failures
	var demo := demo_script()
	if not expect(name, demo != null, "res://demo_main.gd was not found in the test project"):
		return
	if not expect(name, has_functions(demo, ["reconnect_delay"]), "the demo script has no reconnect_delay"):
		return
	# With 0.5 as the random value the jitter is zero, so these are the plain steps.
	var plain := {1: 0.5, 2: 1.0, 3: 2.0, 4: 4.0, 5: 5.0, 6: 5.0, 30: 5.0}
	for attempt in plain:
		var got: float = demo.reconnect_delay(attempt, 0.5)
		expect(name, is_equal_approx(got, plain[attempt]), "attempt %d gave %f, wanted %f" % [attempt, got, plain[attempt]])
	# The lowest and the highest the jitter can make of each step: 20 percent less and 20 percent more.
	var lowest := [0.4, 0.8, 1.6, 3.2, 4.0]
	var highest := [0.6, 1.2, 2.4, 4.8, 6.0]
	for index in lowest.size():
		var low: float = demo.reconnect_delay(index + 1, 0.0)
		var high: float = demo.reconnect_delay(index + 1, 1.0)
		expect(name, is_equal_approx(low, lowest[index]), "attempt %d with 0.0 gave %f, wanted %f" % [index + 1, low, lowest[index]])
		expect(name, is_equal_approx(high, highest[index]), "attempt %d with 1.0 gave %f, wanted %f" % [index + 1, high, highest[index]])
	expect(name, is_equal_approx(demo.reconnect_delay(100, 0.0), 4.0), "attempt 100 with 0.0")
	expect(name, is_equal_approx(demo.reconnect_delay(2, 0.25), 0.9), "attempt 2 with 0.25 gave %f" % demo.reconnect_delay(2, 0.25))
	# A random value outside 0 to 1 is cut to it, and an attempt below 1 counts as the first.
	expect(name, is_equal_approx(demo.reconnect_delay(1, -3.0), demo.reconnect_delay(1, 0.0)), "a random value below 0")
	expect(name, is_equal_approx(demo.reconnect_delay(1, 7.0), demo.reconnect_delay(1, 1.0)), "a random value above 1")
	expect(name, is_equal_approx(demo.reconnect_delay(0, 0.5), 0.5), "attempt 0")
	expect(name, is_equal_approx(demo.reconnect_delay(-4, 0.5), 0.5), "attempt -4")
	expect(name, is_equal_approx(demo.reconnect_delay(1000000, 0.5), 5.0), "attempt 1000000")
	# Later attempts never wait less, for the same random value.
	for random_value in [0.0, 0.5, 1.0]:
		for attempt in range(1, 12):
			var now: float = demo.reconnect_delay(attempt, random_value)
			var next: float = demo.reconnect_delay(attempt + 1, random_value)
			expect(name, next >= now - 0.000001, "attempt %d waits %f and attempt %d only %f (random %f)" % [attempt, now, attempt + 1, next, random_value])
	# Whatever the attempt and the random value, the wait stays between 0.4 and 6 seconds.
	var out_of_bounds := 0
	for attempt in range(1, 51):
		for step in 11:
			var seconds: float = demo.reconnect_delay(attempt, step / 10.0)
			if seconds < 0.4 - 0.000001 or seconds > 6.0 + 0.000001:
				out_of_bounds += 1
	expect(name, out_of_bounds == 0, "%d waits were outside 0.4 to 6 seconds" % out_of_bounds)
	# The same arguments give the same answer, and the random value is really used.
	expect(name, demo.reconnect_delay(3, 0.37) == demo.reconnect_delay(3, 0.37), "two equal calls differ")
	expect(name, demo.reconnect_delay(3, 0.0) < demo.reconnect_delay(3, 1.0), "the random value changes nothing")
	finish(name, before)


func check_demo_reconnect_text_and_decision() -> void:
	var name := "demo_reconnect_text_and_decision"
	var before := failures
	var demo := demo_script()
	if not expect(name, demo != null, "res://demo_main.gd was not found in the test project"):
		return
	if not expect(name, has_functions(demo, ["reconnect_text", "wants_reconnect"]), "the demo script lacks reconnect_text or wants_reconnect"):
		return
	var texts := [
		[0.5, 1, "reconnecting in 1 s (attempt 1)"],
		[4.2, 3, "reconnecting in 5 s (attempt 3)"],
		[2.0, 2, "reconnecting in 2 s (attempt 2)"],
		[0.0, 0, "reconnecting in 1 s (attempt 1)"],
	]
	for row in texts:
		var got: String = demo.reconnect_text(row[0], row[1])
		expect(name, got == row[2], "reconnect_text(%f, %d) gave '%s', wanted '%s'" % [row[0], row[1], got, row[2]])
	# Only a connection that fell, when the demo did not ask for it, is worth trying again.
	for state in [TesseraClient.State.DISCONNECTED, TesseraClient.State.CONNECTING, TesseraClient.State.HANDSHAKING, TesseraClient.State.CONNECTED, TesseraClient.State.REJECTED]:
		var wanted: bool = state == TesseraClient.State.DISCONNECTED
		expect(name, demo.wants_reconnect(state, false) == wanted, "wants_reconnect(%d, false) gave %s" % [state, str(demo.wants_reconnect(state, false))])
		expect(name, demo.wants_reconnect(state, true) == false, "wants_reconnect(%d, true) gave true" % state)
	finish(name, before)


# The wait before a retry is an absolute time taken after the try returns, so a try that blocks (a host name that takes
# seconds to look up) does not count against the wait. This plays the frames of the demo on a clock of our own.
func check_demo_retry_deadline_counts_from_the_end_of_the_try() -> void:
	var name := "demo_retry_deadline_counts_from_the_end_of_the_try"
	var before := failures
	var demo := demo_script()
	if not expect(name, demo != null, "res://demo_main.gd was not found in the test project"):
		return
	if not expect(name, has_functions(demo, ["retry_deadline", "retry_is_due", "retry_seconds_left"]), "the demo script lacks the retry deadline functions"):
		return
	expect(name, demo.retry_deadline(10000, 0.5) == 10500, "retry_deadline(10000, 0.5) gave %d" % demo.retry_deadline(10000, 0.5))
	expect(name, demo.retry_deadline(0, 4.8) == 4800, "retry_deadline(0, 4.8) gave %d" % demo.retry_deadline(0, 4.8))
	# Nothing waiting: never due, nothing left.
	expect(name, not demo.retry_is_due(-1, 1000000), "a retry that is not scheduled is due")
	expect(name, demo.retry_seconds_left(-1, 1000000) == 0.0, "seconds left for a retry that is not scheduled")
	# Due exactly at the deadline, not a millisecond before.
	expect(name, not demo.retry_is_due(9500, 9499) and demo.retry_is_due(9500, 9500) and demo.retry_is_due(9500, 99999), "the edge of the deadline")
	expect(name, is_equal_approx(demo.retry_seconds_left(9500, 9000), 0.5), "seconds left at 9000: %f" % demo.retry_seconds_left(9500, 9000))
	expect(name, demo.retry_seconds_left(9500, 9700) == 0.0, "seconds left after the deadline is not 0")
	# The frames of a try that blocks for 8 s: the try starts at 1000 ms and returns at 9000 ms, and the wait of
	# 0.5 s is scheduled then. The first frame after it is 16 ms later, with a delta of 8 s that must not count.
	var now := 9000
	var retry_at: int = demo.retry_deadline(now, 0.5)
	var frames := 0
	while not demo.retry_is_due(retry_at, now) and frames < 1000:
		now += 16
		frames += 1
	expect(name, now - 9000 >= 500 and now - 9000 < 516, "the retry came %d ms after the try ended, wanted 500" % (now - 9000))
	expect(name, frames > 25, "the retry was due after %d frames" % frames)
	# A frame that itself takes 3 s (the window froze) is still one retry, not one for every frame it missed.
	retry_at = demo.retry_deadline(now, 1.0)
	now += 3000
	expect(name, demo.retry_is_due(retry_at, now), "not due after a frame of 3 s")
	finish(name, before)


# The port comes from --port=; anything that is not a whole number from 1 to 65535 is an error shown once, and the demo
# does not try to connect (a port of 0 would be tried for ever).
func check_demo_port_argument_is_checked() -> void:
	var name := "demo_port_argument_is_checked"
	var before := failures
	var demo := demo_script()
	if not expect(name, demo != null, "res://demo_main.gd was not found in the test project"):
		return
	if not expect(name, has_functions(demo, ["parse_port", "apply_arguments", "_try_to_connect"]), "the demo script lacks parse_port or apply_arguments"):
		return
	var good := {"1": 1, "7777": 7777, "65535": 65535}
	for text in good:
		expect(name, demo.parse_port(text) == good[text], "parse_port('%s') gave %d" % [text, demo.parse_port(text)])
	for text in ["", "abc", "0", "-5", "65536", "70000", "12x", " 80", "1.5", "99999999999999999999"]:
		expect(name, demo.parse_port(text) == -1, "parse_port('%s') gave %d" % [text, demo.parse_port(text)])
	var node: Node3D = demo.new()
	node.apply_arguments(PackedStringArray(["--host=example.test", "--port=8123"]))
	expect(name, node.host == "example.test" and node.port == 8123 and node.port_error == "", "good arguments: %s %d '%s'" % [node.host, node.port, node.port_error])
	node.apply_arguments(PackedStringArray(["--port=abc"]))
	expect(name, node.port_error.contains("abc"), "the error does not show the value: '%s'" % node.port_error)
	# No try, no signal and nothing scheduled.
	node._try_to_connect()
	expect(name, node.client.get_state() == TesseraClient.State.DISCONNECTED, "the client tried to connect with a bad port")
	expect(name, node.retry_at == -1 and node.attempt == 0, "a retry was scheduled with a bad port: %d, %d" % [node.retry_at, node.attempt])
	node.free()
	finish(name, before)


# The demo itself, as a node in the tree of the test, so that its handlers run for real. Its _ready reads --port= from the
# command line of this script, which is the first example server: that server refuses the demo (its schema has a
# second type), which is the refusal case. Then the node is pointed at the third server, which has the entities the
# demo draws, and the drop is made the way the extension makes it: the client goes to disconnected and sends the
# signal (a drop of the real server is checked in the checks above; here the signal is sent by hand so that it comes
# when this script wants it).
func check_demo_reconnects_after_a_drop_and_stops_when_it_should() -> void:
	var name := "demo_reconnects_after_a_drop_and_stops_when_it_should"
	var before := failures
	var demo := demo_script()
	if not expect(name, demo != null and has_functions(demo, ["_on_disconnected", "_on_rejected", "_try_to_connect", "_leave", "apply_arguments"]), "the demo script lacks its handlers"):
		return
	var node: Node3D = demo.new()
	root.add_child(node)
	# 1. A server that refuses is not tried again.
	var refused: bool = await pump([], func(): return node.client.get_state() == TesseraClient.State.REJECTED, 10.0)
	expect(name, refused, "the demo was not refused by the first server (state %d)" % node.client.get_state())
	expect(name, node.retry_at == -1 and node.attempt == 0, "a retry is waiting after a refusal: %d, %d" % [node.retry_at, node.attempt])
	node.client.emit_signal("disconnected")  # even a stray signal must not start a wait while the state is refused
	expect(name, node.retry_at == -1, "a retry was scheduled in the state refused")
	await pump([], func(): return false, 1.0)
	expect(name, node.client.get_state() == TesseraClient.State.REJECTED and node.retry_at == -1, "the demo tried again after a refusal")
	# 2. Connected to a server that takes it.
	node.port = input_port
	node._try_to_connect()
	var joined: bool = await pump([], func(): return node.client.get_state() == TesseraClient.State.CONNECTED, 10.0)
	if not expect(name, joined, "the demo did not connect to the player server (state %d)" % node.client.get_state()):
		node.free()
		return
	expect(name, node.attempt == 0 and node.retry_at == -1, "a wait is left after connecting")
	# 3. A drop that nobody asked for: the wait is scheduled, the try is not made inside the signal, and the try
	# comes by itself later.
	node.client.disconnect_from_server()
	node.client.emit_signal("disconnected")
	expect(name, node.client.get_state() == TesseraClient.State.DISCONNECTED, "the demo connected from inside the signal (state %d)" % node.client.get_state())
	expect(name, node.attempt == 1, "attempt %d after the drop" % node.attempt)
	var left: int = node.retry_at - Time.get_ticks_msec()
	expect(name, node.retry_at >= 0 and left > 0 and left <= 650, "the first wait is %d ms, wanted 400 to 600" % left)
	var back: bool = await pump([], func(): return node.client.get_state() == TesseraClient.State.CONNECTED, 6.0)
	expect(name, back, "the demo did not come back (state %d)" % node.client.get_state())
	expect(name, node.attempt == 0 and node.retry_at == -1, "a wait is left after coming back: %d, %d" % [node.attempt, node.retry_at])
	# 4. Leaving on purpose: a wait that is already scheduled is dropped, and a later signal does not start one.
	node.client.disconnect_from_server()
	node.client.emit_signal("disconnected")
	expect(name, node.retry_at >= 0, "no wait after the second drop")
	node.notification(Node.NOTIFICATION_WM_CLOSE_REQUEST)
	expect(name, node.left_on_purpose and node.retry_at == -1, "closing the window left a wait: %d" % node.retry_at)
	var attempts_before: int = node.attempt
	node.client.emit_signal("disconnected")
	expect(name, node.retry_at == -1 and node.attempt == attempts_before, "a wait was scheduled after the demo left on purpose")
	await pump([], func(): return false, 1.5)
	expect(name, node.client.get_state() == TesseraClient.State.DISCONNECTED, "the demo connected again after it left on purpose (state %d)" % node.client.get_state())
	node.free()
	# 5. A try that fails at once (no signal comes with it) still schedules the next one, and the next ones come.
	var failing: Node3D = demo.new()
	root.add_child(failing)
	await pump([], func(): return failing.client.get_state() == TesseraClient.State.REJECTED, 10.0)
	failing.client.disconnect_from_server()
	failing.client.schema = TesseraSchema.new()  # connect_to answers an error at once for an empty schema
	failing._try_to_connect()
	expect(name, failing.retry_at >= 0 and failing.attempt == 1, "no wait after a try that failed at once: %d, %d" % [failing.retry_at, failing.attempt])
	await pump([], func(): return failing.attempt >= 2, 4.0)
	expect(name, failing.attempt >= 2, "the next try did not come: attempt %d" % failing.attempt)
	failing.free()
	finish(name, before)


# ----- coming back after a drop -----
# What the demo counts on when it tries again: the same client connects once more after a drop, as a new player,
# with the interpolation still set and no prediction until the game sets it again.

func check_the_same_client_connects_again_and_again() -> void:
	var name := "the_same_client_connects_again_and_again"
	var before := failures
	var client := make_player_client()
	var seen := {"connected": 0, "disconnected": 0}
	client.connected.connect(func(): seen["connected"] += 1)
	client.disconnected.connect(func(): seen["disconnected"] += 1)
	# Set once, before the first connection: it has to last through all of them.
	expect(name, client.set_interpolation() == OK, "set_interpolation failed: " + client.get_last_error())
	var previous_entity := -1
	for cycle in 3:
		var label := "%s (round %d)" % [name, cycle + 1]
		expect(label, client.connect_to("127.0.0.1", input_port) == OK, "connect_to failed: " + client.get_last_error())
		expect(label, not client.is_predicting(), "predicting before it was set again")
		expect(label, client.get_interpolation_stats()["state"] == "waiting", "interpolation: %s" % str(client.get_interpolation_stats()))
		var ready: bool = await pump([client], func(): return client.get_state() == TesseraClient.State.CONNECTED and find_own_entity(client) != -1, 10.0)
		if not expect(label, ready, "state %d, own entity %d" % [client.get_state(), find_own_entity(client)]):
			client.disconnect_from_server()
			continue
		var own := find_own_entity(client)
		expect(label, client.get_connection_id() >= 0, "connection id %d" % client.get_connection_id())
		expect(label, client.get_property(own, "owner") == client.get_connection_id(), "the owner of the entity is not this connection")
		# The number of the connection can be one an earlier connection had; the entity is a new one.
		expect(label, own != previous_entity, "the entity of the round before came back")
		previous_entity = own
		expect(label, not client.is_predicting(), "predicting before set_prediction")
		if await start_prediction(client, make_rule(), label):
			var running: bool = await pump([client], func(): return client.get_interpolation_stats()["state"] == "running", 5.0)
			var stats: Dictionary = client.get_interpolation_stats()
			expect(label, running, "interpolation: %s" % str(stats))
			expect(label, stats["delay_ticks"] == 2 and stats["snap_distance"] == 2.5, "interpolation settings: %s" % str(stats))
		client.disconnect_from_server()
		expect(label, client.get_entities().size() == 0, "entities after disconnect_from_server")
		expect(label, client.get_connection_id() == -1, "a connection id after disconnect_from_server")
		expect(label, not client.is_predicting(), "still predicting after disconnect_from_server")
		expect(label, client.get_prediction_stats()["state"] == "off", "prediction: %s" % str(client.get_prediction_stats()))
	expect(name, seen["connected"] == 3, "connected was emitted %d times" % seen["connected"])
	expect(name, seen["disconnected"] == 0, "disconnected was emitted %d times for drops the game asked for" % seen["disconnected"])
	finish(name, before)


# The client of the check that stopped the second server comes back when the script says START_SERVER (the runner
# starts a new server on the same port), with the waits of the demo.
func check_the_same_client_returns_after_the_server_restarts(client: TesseraClient) -> void:
	var name := "the_same_client_returns_after_the_server_restarts"
	var before := failures
	var demo := demo_script()
	if not expect(name, demo != null and has_functions(demo, ["reconnect_delay"]), "the demo script is not in the test project"):
		return
	if not expect(name, client != null and client.get_state() == TesseraClient.State.DISCONNECTED, "the client of the server that went away is not disconnected"):
		return
	var seen := {"connected": 0, "disconnected": 0, "removed": 0}
	client.connected.connect(func(): seen["connected"] += 1)
	client.disconnected.connect(func(): seen["disconnected"] += 1)
	client.entity_removed.connect(func(_id): seen["removed"] += 1)
	expect(name, client.set_interpolation() == OK, "set_interpolation failed: " + client.get_last_error())
	print("START_SERVER")
	var attempt := 1
	var tries := 0
	var back := false
	while attempt <= 4 and not back:
		await pump([client], func(): return false, demo.reconnect_delay(attempt, 0.5))
		if not expect(name, client.connect_to("127.0.0.1", doomed_port) == OK, "connect_to failed: " + client.get_last_error()):
			break
		tries += 1
		await pump([client], func(): return client.get_state() == TesseraClient.State.CONNECTED or client.get_state() == TesseraClient.State.DISCONNECTED, 6.0)
		back = client.get_state() == TesseraClient.State.CONNECTED
		if not back:
			attempt += 1
	print("the client came back after ", tries, " attempt(s)")
	if not expect(name, back, "did not come back in 4 attempts"):
		client.disconnect_from_server()
		return
	var arrived: bool = await pump([client], func(): return client.get_entities().size() == ENTITY_COUNT and client.get_interpolation_stats()["state"] == "running", 10.0)
	expect(name, arrived, "%d entities, interpolation %s" % [client.get_entities().size(), str(client.get_interpolation_stats())])
	expect(name, seen["connected"] == 1, "connected was emitted %d times" % seen["connected"])
	expect(name, seen["removed"] == 0, "entity_removed was emitted %d times while coming back" % seen["removed"])
	# An attempt that fails gives a disconnected signal, which is what the demo waits for to try again.
	expect(name, seen["disconnected"] <= tries - 1, "disconnected was emitted %d times for %d attempts" % [seen["disconnected"], tries])
	expect(name, client.get_connection_id() >= 0, "connection id %d" % client.get_connection_id())
	var stats: Dictionary = client.get_interpolation_stats()
	expect(name, stats["delay_ticks"] == 2, "interpolation settings: %s" % str(stats))
	var inside := true
	for id in client.get_entities():
		var position = client.get_property(id, "position")
		inside = inside and position is Vector3 and within_world(position)
	expect(name, inside, "a value outside the world")
	client.disconnect_from_server()
	finish(name, before)
