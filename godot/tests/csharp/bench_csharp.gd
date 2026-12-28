## Warm up to tick 30, then measure the runner and a separate pass through
## the local simulation, packet read and view update.
extends SceneTree

var frames := 240
var runner: PurrRunner


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if not args.is_empty():
		frames = int(args[0])
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		printerr("FAIL: C# bench match stopped: " + runner.error)
		quit(1)
		return true
	if runner.packet == null or runner.packet.tick < 30:
		return false

	# Verify view_want filtering is active (not falling back to want_all)
	if runner._want_all_last:
		printerr("FAIL: view_want filtering is inactive (_want_all_last == true) on DemoCSharp")
		quit(1)
		return true
	for cls in ["Arena", "Player", "Target", "Bullet", "Crate"]:
		if not runner._watched_set.has(cls):
			printerr("FAIL: view_want _watched_set missing C# class %s (has %s)" % [cls, str(runner._watched_set.keys())])
			quit(1)
			return true

	var metrics := preload("res://tests/view_times.gd").measure(runner, frames)
	if metrics.is_empty():
		printerr("FAIL: view benchmark stopped or made no progress: " + runner.error)
		quit(1)
		return true
	var helper := Node.new()
	helper.set_script(load("res://tests/csharp/CSharpTestHelper.cs"))
	root.add_child(helper)
	print("bench: ", helper.call("CommandAllocations", current_scene.get_node("Arena")))
	print("bench: %d frames, runner median %d us (tick %d)" % [frames, metrics.medianUs, runner.packet.tick])
	print("PURR_CONFORMANCE " + JSON.stringify({"scenario": "C11_frame_perf", "frontend": "godot-csharp", "pass": true, "ticks": runner.packet.tick, "metrics": metrics}, "", false))
	quit(0)
	return true
