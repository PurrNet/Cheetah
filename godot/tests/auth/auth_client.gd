## The second machine of auth_host.gd: `-- <address>:<port>`. Says what came of it in user://auth_client.json.
extends "auth_joins.gd"

const RESULT := "user://auth_client.json"

var over := false


func _initialize() -> void:
	crash = "The host couldn't check this player. Try again."
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))


func join(runner: PurrRunner) -> bool:
	runner.bind_address = "127.0.0.1"
	runner.godot_network = true
	return Session.join(OS.get_cmdline_user_args()[0])


func _process(_delta: float) -> bool:
	if over:
		return true
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null or runner.packet == null:
		return runner != null and runner.error != "" and fail(runner.error)
	if joins(runner) and not over:
		_write("", player)
	return over


func fail(message: String) -> bool:
	printerr("FAIL: client: " + message)
	_write(message, 0)
	return true


func _write(message: String, me: int) -> void:
	over = true
	var f := FileAccess.open(RESULT + ".part", FileAccess.WRITE)
	f.store_string(JSON.stringify({"failure": message, "player": me}))
	f.close()
	DirAccess.rename_absolute(ProjectSettings.globalize_path(RESULT + ".part"), ProjectSettings.globalize_path(RESULT))
	quit(1 if message != "" else 0)
