## What a view of long lists costs a frame: ledger.gd's three of 4096, each with one element changed a tick, and that
## the node has the match's values, as the types its script gives them.
extends SceneTree

var frames := 300
var runner: PurrRunner


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		printerr("FAIL the match stopped: " + runner.error)
		quit(1)
		return true
	if runner.packet == null or runner.packet.tick < 30:
		return false
	var metrics := preload("res://tests/view_times.gd").measure(runner, frames)
	var ledger: Node = current_scene.get_node("Ledger")
	var at: int = ledger.beats % 4096
	var good: bool = not metrics.is_empty() and ledger.beats > frames and ledger.heights.size() == 4096 and ledger.points.size() == 4096 and ledger.marks.size() == 4096
	good = good and ledger.heights[at] == float(-ledger.beats) and ledger.points[at] == Vector3(0.0, ledger.beats, 0.0) and ledger.marks[at] == -ledger.beats
	good = good and ledger.marks.get_typed_builtin() == TYPE_INT
	if not good:
		printerr("FAIL: the ledger's lists aren't the match's: ", metrics, " at ", ledger.beats)
		quit(1)
		return true
	print("bench: three lists of 4096, one element of each changed a tick: read %d us, show %d us" % [metrics.readP50Us, metrics.showP50Us])
	quit(0)
	return true
