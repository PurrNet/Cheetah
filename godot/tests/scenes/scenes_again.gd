## purr_godot_scenes: what takes another scene's place, on one machine with no window.
## The level again and then the next, by the arena's commands: the old level's plain nodes are gone before the new one's
## wake, as where Godot changes a scene (scene_radio.gd). Then a match saved in the next level is loaded after this
## machine's own code left it, for a menu and for another copy of that level: its level takes their place.
extends SceneTree

const Radio := preload("res://tests/scenes/scene_radio.gd")
const RIG := "res://tests/scenes/rig.tscn"
const LEVEL_2 := "res://tests/scenes/level_2.tscn"

var failed := ""


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	_play.call_deferred()


func _play() -> void:
	if await _until(func() -> bool: return _arena() != null and Match.tick > 30, "the match in the first level"):
		await _changes("restart", RIG)
	if failed == "":
		await _changes("next", LEVEL_2)
	var runner := root.get_node("Purr") as PurrRunner
	var saved := runner.save_checkpoint() if failed == "" else PackedByteArray()
	if failed == "" and saved.is_empty():
		failed = "the match couldn't be saved"
	for own in ["a menu", "a copy of the level"]:
		if failed == "":
			await _loads(runner, saved, own)
	if failed != "":
		printerr("FAIL: " + failed)
	else:
		print("ok: a level's old nodes are gone before its next one's wake, and a saved match takes a menu's place")
	quit(0 if failed == "" else 1)


func _changes(command: String, path: String) -> void:
	var was := current_scene
	var born := _arena().born
	Radio.heard.clear()
	if not Simulated.send_command(Callable(_arena(), command), []):
		failed = "couldn't send %s" % command
		return
	await _until(func() -> bool: return not is_instance_valid(was) and _shows(path) and _arena().born > born, "%s after %s" % [path, command])
	await _frames(5)
	_alone(command, ["gone", "ready"])


func _loads(runner: PurrRunner, saved: PackedByteArray, own: String) -> void:
	var menu := Node.new()
	menu.name = "Menu"
	var packed := PackedScene.new()
	packed.pack(menu)
	menu.free()
	if own == "a menu":
		change_scene_to_packed(packed)
	else:
		change_scene_to_file(LEVEL_2)
	var level := current_scene
	await _until(func() -> bool: return current_scene != null and current_scene != level, own)
	await _frames(5)
	var left := current_scene
	Radio.heard.clear()
	if not runner.load_checkpoint(saved):
		failed = "the saved match couldn't be loaded in %s" % own
		return
	await _until(func() -> bool: return not is_instance_valid(left) and _shows(LEVEL_2), "the saved match in the place of %s" % own)
	var tick := Match.tick
	await _until(func() -> bool: return Match.tick > tick + 10, "the saved match to go on")
	_alone("the saved match loaded in %s" % own, ["ready"] if own == "a menu" else ["gone", "ready"])


# One level in the tree, its radio in it, which heard nothing of another
func _alone(after: String, heard: Array) -> void:
	if failed != "":
		return
	var levels := root.get_children().filter(func(one: Node) -> bool: return one.has_node("Arena") or one.name == "Menu")
	if levels.size() != 1:
		failed = "after %s, the tree has the scenes %s" % [after, levels]
	elif Array(Radio.heard) != heard:
		failed = "after %s, the level's plain node heard %s, not %s" % [after, Radio.heard, heard]
	elif not is_instance_valid(Radio.instance) or Radio.instance.owner != current_scene:
		failed = "after %s, the level's plain node isn't there" % after


func _shows(path: String) -> bool:
	return current_scene != null and current_scene.scene_file_path == path and _arena() != null \
		and _arena().owner == current_scene


func _arena() -> SceneArena:
	var arenas := Simulated.find_all(SceneArena)
	return arenas[0] if arenas.size() == 1 else null


func _frames(count: int) -> void:
	for i in count:
		await process_frame


func _until(done: Callable, what: String) -> bool:
	var limit := Time.get_ticks_msec() + 20000
	while failed == "" and not done.call():
		if Time.get_ticks_msec() > limit:
			failed = "waited 20 seconds for %s (the scene is %s)" % [what, current_scene.scene_file_path if current_scene else "none"]
		await process_frame
	return failed == ""
