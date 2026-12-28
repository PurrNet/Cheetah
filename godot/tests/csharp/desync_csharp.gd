## Live desync check on DemoCSharp: enables simulation.desync_check(true) for 90+ ticks
## and verifies zero determinism problems are reported.
extends SceneTree

var phase := 0
var at := 0
var problems := PackedStringArray()


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if Time.get_ticks_msec() > 90000:
		return _finish("FAIL: C# desync check timed out at phase %d, tick %d" % [phase, tick])
	if runner and runner.error != "":
		return _finish("FAIL: " + runner.error)
	if runner == null or tick < 10:
		return false

	match phase:
		0:
			runner.logged.connect(func(kind: int, text: String) -> void:
				if kind == PurrRunner.Log.PROBLEM:
					problems.append(text))
			runner.simulation.desync_check(true)
			phase = 1
			at = tick
		1:
			if tick < at + 90:
				return false
			if not problems.is_empty():
				return _finish("FAIL: C# desync check reported problems:\n" + "\n".join(problems))
			print("ok: C# desync check: %d ticks re-verified, 0 desyncs" % (tick - at))
			runner.simulation.desync_check(false)
			return _finish("")
	return false


func _finish(failure: String) -> bool:
	if failure != "":
		printerr(failure)
	quit(1 if failure != "" else 0)
	return true
