## purr_godot_aim: what simulated code asks of the camera of the player who owns a node, on
## two machines with no window. This process opens the rig's match on Godot's UDP (127.0.0.1) and starts a second
## Godot (aim_client.gd) that joins it; each points its mouse at a pixel of its own (HOST_AT, CLIENT_AT), handed to
## Godot's Input as a mouse would be. Each player gets an Aimer it owns (aim_spawner.gd), whose tick keeps its owner's
## camera ray through its owner's pointer. On both machines, each Aimer must hold the ray this machine's camera casts
## through its owner's pixel, a place 10 m along it and the pixel as a fraction of the screen: the host's from the
## host's pointer and the client's from the client's, the same on both. Each also keeps its owner's camera, as every
## input carries it, and counts its owner's presses: the host's, each let go of again before the next frame. (A client's
## may be in an input that comes late, whose tick the server ran with the last: aim_client.gd stalls.)
## Half way the host's "fire" is bound to J alone, as a game's settings menu does: the mouse's button stops firing there,
## and goes on where the client holds it.
extends SceneTree

const PORT := 45879
const HOST_AT := Vector2(100.0, 150.0)
const CLIENT_AT := Vector2(700.0, 420.0)
const HOST_YAW := 1.25
const CLIENT_YAW := -2.5
const RESULT := "user://aim_client.json"
const LIMIT_MS := 60000
const TAPS := 9   # T, the left mouse button and a pad's A, twice; then J, the mouse's button and Input.action_press
const REBOUND := 6   # "fire" is J alone from here on
const FIRED := 6

static var taps := 0
static var tapped := 0   # The tick of the last

var opened := false
var client := -1
var mine_ok := ""
var look := Look.new()
var fired := false


func _initialize() -> void:
	DirAccess.remove_absolute(ProjectSettings.globalize_path(RESULT))
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _finish(["the host's runner failed: " + runner.error])
	point(HOST_AT)
	fired = give(runner, look, HOST_YAW, fired)
	tap(runner, HOST_AT)
	if not opened and runner.simulation and runner.packet and runner.packet.tick > 5:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not runner.request(PurrRunner.Request.OPEN, "", PORT):
			return _finish(["the host couldn't open its match: the error above says why"])
		opened = true
	if opened and client < 0 and runner.status.get("open", false):
		client = OS.create_process(OS.get_executable_path(), ["--headless", "--path",
			ProjectSettings.globalize_path("res://"), "--script", "res://tests/aim/aim_client.gd", "--", str(PORT)])
		if client < 0:
			return _finish(["couldn't start the second Godot"])
	if client > 0 and mine_ok == "":
		var seen := aimed(runner, HOST_AT, CLIENT_AT)
		if seen.begins_with("ok"):
			mine_ok = seen.substr(3)
	# The client's input reaches the host's match some ticks after its own, so its Aimer's ray is the client's once a
	# correction has played out here: the client's answer, then this machine's own, until the limit
	if FileAccess.file_exists(RESULT) and FileAccess.get_file_as_string(RESULT).ends_with("}"):   # (else it is being written)
		var r = JSON.parse_string(FileAccess.get_file_as_string(RESULT))
		if typeof(r) == TYPE_DICTIONARY and r.get("done", false) and (mine_ok != "" or not r.get("failures", []).is_empty()):
			var failures := []
			for f in r.get("failures", []):
				failures.append("client: " + str(f))
			return _finish(failures, "ok: two machines with no window, each Aimer the ray of its owner's camera through its owner's pointer, the same on both (host: %s; client: %s)" % [mine_ok, r.get("seen", "")])
	if Time.get_ticks_msec() > LIMIT_MS:
		return _finish(["the client said nothing in %d ms; the host saw: %s" % [LIMIT_MS, aimed(runner, HOST_AT, CLIENT_AT)]])
	return false


## The mouse at `at`, as Godot's Input hears a mouse move
static func point(at: Vector2) -> void:
	var move := InputEventMouseMotion.new()
	move.position = at
	move.global_position = at
	Input.parse_input_event(move)


## Once both Aimers are here, a press every few ticks, let go of before the runner reads anything
static func tap(runner: PurrRunner, at: Vector2) -> void:
	if taps == TAPS or runner.packet == null or runner.packet.tick < tapped + 4 or Simulated.find_all(Aimer).size() != 2:
		return
	if taps == REBOUND:
		InputMap.action_erase_events("fire")
		InputMap.action_add_event("fire", _key(KEY_J, false))
	for pressed: bool in [true, false]:
		match taps:
			0, 3:
				Input.parse_input_event(_key(KEY_T, pressed))
			1, 4, 7:
				mouse(at, pressed)
			2, 5:
				var pad := InputEventJoypadButton.new()
				pad.button_index = JOY_BUTTON_A
				pad.pressed = pressed
				Input.parse_input_event(pad)
			6:
				Input.parse_input_event(_key(KEY_J, pressed))
			8:
				if pressed:
					Input.action_press("fire")
				else:
					Input.action_release("fire")
	Input.flush_buffered_events()
	taps += 1
	tapped = runner.packet.tick
	if taps == TAPS:
		mouse(at, true)   # (held from here on, and nothing to this machine's "fire")


static func _key(code: Key, pressed: bool) -> InputEventKey:
	var key := InputEventKey.new()
	key.physical_keycode = code
	key.pressed = pressed
	return key


static func mouse(at: Vector2, pressed: bool) -> void:
	var button := InputEventMouseButton.new()
	button.button_index = MOUSE_BUTTON_LEFT
	button.position = at
	button.global_position = at
	button.pressed = pressed
	Input.parse_input_event(button)


## This machine's own input (Look): its yaw, the Aimer it owns, and once both Aimers are here one frame's press, shorter
## than a tick, which is in one tick of the match on both machines
static func give(runner: PurrRunner, given: Look, yaw: float, fired: bool, ready := true) -> bool:
	var aimers := Simulated.find_all(Aimer)
	given.yaw = yaw
	given.fire = ready and not fired and aimers.size() == 2 and runner.packet and runner.packet.tick % 2 == 0
	given.at = null
	for a: Aimer in aimers:
		if a.is_owner:
			given.at = a
	if not runner.set_input(given):
		printerr("FAIL: Purr.set_input said no")
	return fired or given.fire


## "ok ..." where each Aimer holds what this machine's camera says through its owner's pixel (the host's at `host_at`,
## the other player's at `other_at`), else what differs
static func aimed(runner: PurrRunner, host_at: Vector2, other_at: Vector2) -> String:
	var tree := runner.get_tree()
	var cam := tree.root.get_camera_3d()
	if cam == null:
		return "the rig's camera isn't current"
	var size := tree.root.get_visible_rect().size
	var aimers := Simulated.find_all(Aimer)
	if aimers.size() != 2:
		return "%d Aimers, and two players are in the match" % aimers.size()
	var server: bool = runner.status.get("server", false)
	if server and (taps < TAPS or int(runner.status.get("verified_tick", 0)) < tapped + 4):
		return "%d of %d presses made" % [taps, TAPS]
	var host_player := -1
	for a: Aimer in aimers:
		if a.is_owner == server:
			host_player = a.owner_id
	var said := PackedStringArray()
	for a: Aimer in aimers:
		var at := host_at if a.owner_id == host_player else other_at
		var want_from := cam.project_ray_origin(at)
		var want_dir := cam.project_ray_normal(at)
		var want_ten := cam.project_position(at, 10.0)
		if not a.ray_dir.is_equal_approx(want_dir) or not a.ray_from.is_equal_approx(want_from) \
				or not a.at_ten.is_equal_approx(want_ten) or not a.share.is_equal_approx(at / size):
			return "player %d's Aimer holds the ray %s from %s, 10 m %s, a share %s; its owner's pixel %s gives %s from %s, %s, %s (a screen %s)" % [
				a.owner_id, a.ray_dir, a.ray_from, a.at_ten, a.share, at, want_dir, want_from, want_ten, at / size, size]
		var want_yaw := HOST_YAW if a.owner_id == host_player else CLIENT_YAW
		if a.yaw != want_yaw or a.doubled != want_yaw * 2.0 or a.zoom != 1.5 or a.shots != 1 or a.marked != a:
			return "player %d's Aimer has the input yaw %s, doubled %s, zoom %s, %d shots and %s; its owner set yaw %s, zoom 1.5, one shot and its own Aimer" % [
				a.owner_id, a.yaw, a.doubled, a.zoom, a.shots, a.marked, want_yaw]
		if a.owner_id == host_player and (a.keyed != 2 or a.fired != FIRED):
			return "player %d's Aimer heard %d presses of T and %d of \"fire\"; its owner tapped T twice, the mouse's button and the pad's twice each, then J and Input.action_press once each, with \"fire\" bound to J" % [
				a.owner_id, a.keyed, a.fired]
		if a.held != (a.owner_id != host_player):
			return "player %d's Aimer has \"fire\" %s; both players hold the mouse's button, which is the client's \"fire\" and no longer the host's" % [
				a.owner_id, "held" if a.held else "let go of"]
		var turn := cam.global_basis
		var lens := Vector4(a.lens.x, a.lens.y, a.planes.x, a.planes.y)
		var want_lens := Vector4(cam.fov, size.x / size.y, cam.near, cam.far)
		if a.eye.distance_to(cam.global_position) > 1e-3 or a.facing.distance_to(-turn.z) > 1e-5 or a.above.distance_to(turn.y) > 1e-5 \
				or (lens - want_lens).length() > 1e-2:
			return "player %d's camera is at %s, looking along %s, its up %s, its lens %s; its owner's is at %s, along %s, up %s, %s" % [
				a.owner_id, a.eye, a.facing, a.above, lens, cam.global_position, -turn.z, turn.y, want_lens]
		said.append("player %d's ray %s through %s" % [a.owner_id, a.ray_dir, at])
	return "ok " + ", ".join(said)


func _finish(failures: Array, ok := "") -> bool:
	if client > 0:
		OS.kill(client)
	if failures.is_empty():
		print(ok)
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return true
