## play.gd of a C# game: PlacedHud.cs says what is wrong in each tick shown, in C#, as a game's own plain script reads it
##   godot --headless --fixed-fps 120 --path <project> --script res://tests/placed/play_csharp.gd
extends SceneTree

var runner: PurrRunner
var frames := 0
var right := 0
var seen := -1


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		return _fail("the match stopped: " + runner.error)
	frames += 1
	if frames > 600:
		return _fail("only %d ticks were shown" % right)
	if runner.packet == null or runner.packet.tick < 5 or current_scene.get_node("Knight").Ticks == seen:
		return false
	seen = current_scene.get_node("Knight").Ticks
	var wrong: String = current_scene.get_node("Hud").Wrong()
	if wrong != "":
		return _fail("tick %d: %s" % [seen, wrong])
	right += 1
	if right < 60:
		return false
	print("ok: .purr components on nodes of a C# game, %d ticks" % right)
	quit(0)
	return true


func _fail(why: String) -> bool:
	printerr("FAIL: " + why)
	quit(1)
	return true
