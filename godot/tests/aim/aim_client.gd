## The second machine of aim_host.gd: joins the host on Godot's UDP at 127.0.0.1, points its mouse at CLIENT_AT, and
## once each Aimer holds its owner's ray here writes what it saw to user://aim_client.json for the host.
extends SceneTree

const AimHost := preload("res://tests/aim/aim_host.gd")
const RESULT := "user://aim_client.json"
const LIMIT_MS := 45000

var joined := false
var look := Look.new()
var fired := false
var aim_tick := -1
var holding := false   # the left mouse button, which is this machine's "fire" whatever the host's is


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _write(["the client's runner failed: " + runner.error], "")
	AimHost.point(AimHost.CLIENT_AT)
	if not holding:
		holding = true
		AimHost.mouse(AimHost.CLIENT_AT, true)
	if joined and not runner.status.get("server", true):
		# Establish the guest's aim before stalling. The first predicted pair can
		# appear while the join is still catching up under concurrent builds.
		if aim_tick < 0 and runner.packet:
			for a: Aimer in Simulated.find_all(Aimer):
				if a.is_owner and a.yaw == AimHost.CLIENT_YAW and a.marked == a:
					aim_tick = runner.packet.tick
		var ready := aim_tick >= 0 and int(runner.status.get("verified_tick", 0)) >= aim_tick
		var was_fired := fired
		fired = AimHost.give(runner, look, AimHost.CLIENT_YAW, fired, ready)
		if fired and not was_fired:
			# Stall after submitting a one-frame press, before the runner polls.
			OS.delay_msec(300)
	if not joined and runner.simulation:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not runner.request(PurrRunner.Request.JOIN, "127.0.0.1:" + OS.get_cmdline_user_args()[0]):
			return _write(["the client couldn't join: the error above says why"], "")
		joined = true
	var seen := AimHost.aimed(runner, AimHost.HOST_AT, AimHost.CLIENT_AT)
	if seen.begins_with("ok") and not runner.status.get("server", true):
		return _write([], seen.substr(3))
	if Time.get_ticks_msec() > LIMIT_MS:
		return _write([seen], "")
	return false


func _write(failures: Array, seen: String) -> bool:
	var f := FileAccess.open(RESULT, FileAccess.WRITE)
	f.store_string(JSON.stringify({"done": true, "failures": failures, "seen": seen}))
	f.close()
	quit(0 if failures.is_empty() else 1)
	return true
