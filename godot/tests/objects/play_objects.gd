## Plays the rig of objects of the game's own classes (rig.tscn, the main scene of purr_godot_csharp_objects's copy of the
## demo) until its HUD, plain C# that reads them in each frame, has seen all of their changes, and says what it found wrong.
extends SceneTree


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null or runner.packet == null:
		return false
	if runner.error != "":
		return _done(["PurrRunner failed: " + runner.error])
	var hud := current_scene.get_node("Hud")
	if not hud.Failures.is_empty():
		return _done(hud.Failures)
	if runner.packet.tick > 400:
		return _done(["the HUD hasn't seen the ogre's 120th tick by the match's 400th"])
	return _done([]) if hud.Done else false


func _done(failures: Array) -> bool:
	for f: String in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   plain C# reads the objects of the game's own classes that the match keeps")
	quit(1 if not failures.is_empty() else 0)
	return true
