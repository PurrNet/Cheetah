## The second machine of attributes_host.gd: joins the host on Godot's UDP at 127.0.0.1, plays its own hand, and once both
## racers are as they must be here writes what it saw to user://attributes_client.json for the host.
extends SceneTree

const Host := preload("res://tests/attributes/attributes_host.gd")
const LIMIT_MS := 20000

var joined := false
var hand := Host.Hand.new()


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _write(["the client's runner failed: " + runner.error], "")
	if not joined and runner.simulation:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not runner.request(PurrRunner.Request.JOIN, "127.0.0.1:" + OS.get_cmdline_user_args()[0]):
			return _write(["the client couldn't join: the error above says why"], "")
		joined = true
	if runner.status.get("server", true):
		return false
	hand.play(runner, -2.5, "Guesta")
	var seen := Host.seen(runner, "Hosta", "Guesta", 1.25, -2.5)
	if seen.begins_with("ok"):
		return _write([], seen)
	if Time.get_ticks_msec() > LIMIT_MS:
		return _write([seen], "")
	return false


func _write(failures: Array, seen: String) -> bool:
	var f := FileAccess.open(Host.RESULT, FileAccess.WRITE)
	f.store_string(JSON.stringify({"done": true, "failures": failures, "seen": seen}))
	f.close()
	quit(0 if failures.is_empty() else 1)
	return true
