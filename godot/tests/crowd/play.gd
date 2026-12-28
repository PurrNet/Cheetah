## Measure steady presentation independently of other scene activity and per-bullet Transforms.
extends SceneTree

const FRAMES := 240
const COUNT := 10000


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null:
		return false
	if runner.error != "":
		return _fail(runner.error)
	if runner.packet == null or runner.packet.tick < 30:
		return false
	var bullets := runner.find_all("Bullet")
	var positions := PackedVector3Array()
	if bullets.copy_to(positions, "Position") != COUNT or runner._slot_node.size() != 1:
		return _fail("expected 10,000 bullets and just the spawner's slot")
	if not runner._csharp_batch or runner._cs_slots.size() != 1 or not runner._view_slots.is_empty():
		return _fail("the spawner needs field updates but has no [View] callbacks")
	var start_z := positions[0].z
	var metrics := preload("res://tests/view_times.gd").measure(runner, FRAMES)
	if metrics.is_empty() or metrics.applied != FRAMES:
		return _fail("runner stopped or missed a frame during measurement")
	if bullets.copy_to(positions, "Position") != COUNT or runner._slot_node.size() != 1:
		return _fail("the number of bullets or node slots changed")
	for pos in positions:
		if not pos.z > start_z:
			return _fail("a bullet's position did not advance")
	print("[measured] godot %d bullets: presentation P50=%d us P95=%d us, read P50=%d us, show P50=%d us (%d frames)" % [
		COUNT, metrics.presentationP50Us, metrics.presentationP95Us, metrics.readP50Us, metrics.showP50Us, FRAMES])
	quit(0)
	return true


func _fail(reason: String) -> bool:
	printerr("FAIL: " + reason)
	quit(1)
	return true
