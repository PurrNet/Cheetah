## Session's events and awaited calls from C# (SessionCalls.cs), as session_calls.gd has GDScript's.
extends SceneTree

var calls: Node


func _initialize() -> void:
	var runner := root.get_node("Purr") as PurrRunner
	runner.bind_address = "127.0.0.1"
	runner.godot_network = true
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	calls = load("res://tests/csharp/SessionCalls.cs").new()
	root.add_child(calls)


func _process(_delta: float) -> bool:
	var said: String = calls.call("Said")
	if said == "" and Time.get_ticks_msec() < 45000:
		return false
	print("ok: C#'s Session says how each call went, and who comes and goes" if said == "ok" else "FAILED: " + (said if said != "" else "it waited for good: %s" % calls.call("Told")))
	quit(0 if said == "ok" else 1)
	return true
