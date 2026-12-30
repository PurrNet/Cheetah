## A match saved in one build of the rig (rig.tscn, its scripts GDScript's or C#'s) and gone on from in two others, where the
## scenes and the levels have other numbers (run.cmake edits the rig between them): `save <folder>` saves it with a crate and
## a gem made, and again in the cave; `added <folder>` loads both in a build with one scene and one level more before those;
## `gone <folder>` loads both in one that hasn't the gem's scene, whose gem isn't shown and is named, and has the cave's in
## another file, whose thing is the saved one. `live` builds the
## first of the two while the match plays, and in the cave the rig as it was: what is shown stays the nodes it was.
extends SceneTree

const HERE := "res://tests/numbers/"

var failed := ""
var heard := PackedStringArray()


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	_play.call_deferred()


func _play() -> void:
	var args := OS.get_cmdline_user_args()
	var runner := root.get_node("Purr") as PurrRunner
	runner.logged.connect(func(_kind: int, text: String) -> void: heard.append(text))
	await call("_" + args[0], runner, args[1])
	if failed != "":
		printerr("FAIL: %s\n    said: %s" % [failed, "\n    ".join(heard)])
	else:
		print("ok: %s" % args[0])
	quit(0 if failed == "" else 1)


func _save(runner: PurrRunner, folder: String) -> void:
	await _until(func() -> bool: return _shows({"crate": 1, "gem": 1}), "a crate and a gem")
	_write(runner, folder.path_join("shelf.saved"))
	await _until(func() -> bool: return _level("cave"), "the cave")
	_write(runner, folder.path_join("cave.saved"))


func _added(runner: PurrRunner, folder: String) -> void:
	await _loaded(runner, folder.path_join("shelf.saved"))
	await _until(func() -> bool: return _shows({"crate": 1, "gem": 1}), "the saved crate and gem")
	await _until(func() -> bool: return _shows({"crate": 2, "gem": 1}), "another crate, made since by the shelf's own field")
	await _until(func() -> bool: return _level("cave"), "the cave, by the shelf's own field")
	await _loaded(runner, folder.path_join("shelf.saved"))
	await _until(func() -> bool: return _shows({"crate": 1, "gem": 1}), "the saved crate and gem again")
	await _loaded(runner, folder.path_join("cave.saved"))
	await _until(func() -> bool: return _level("cave"), "the saved cave")
	if failed == "" and "gone from this build" in "\n".join(heard):
		failed = "nothing is gone from this build"


func _gone(runner: PurrRunner, folder: String) -> void:
	await _loaded(runner, folder.path_join("shelf.saved"))
	await _until(func() -> bool: return _shows({"crate": 2}), "the saved crate and the one made since, and no gem")
	if failed == "" and not "gone from this build, so they aren't shown: res://tests/numbers/gem.tscn" in "\n".join(heard):
		failed = "nothing said the gem's scene is gone"
	heard.clear()
	await _loaded(runner, folder.path_join("cave.saved"))
	await _until(func() -> bool: return _level("den") and _seen() > 5, "the saved cave in its new file, whose thing counts on")
	if failed == "" and "gone from this build" in "\n".join(heard):
		failed = "nothing of the cave is gone from this build"


func _live(runner: PurrRunner, _folder: String) -> void:
	await _until(func() -> bool: return _shows({"crate": 1, "gem": 1}), "a crate and a gem")
	var was := FileAccess.get_file_as_string(HERE + "rig.tscn")
	var things := _things()
	await _built(runner, _with_more(was))
	if failed == "" and _things() != things:
		failed = "the crate and the gem aren't the nodes they were, but %s" % _shown()
	await _until(func() -> bool: return _shows({"crate": 2, "gem": 1}), "another crate, made by the new build")
	await _until(func() -> bool: return _level("cave") and _seen() > 0, "the cave, whose thing counts")
	var cave := current_scene
	await _built(runner, was)
	var seen := _seen()
	await _until(func() -> bool: return _seen() > seen + 5, "the cave's thing to count on")
	if failed == "" and current_scene != cave:
		failed = "the cave was opened again"


# The rig with one scene and one level more, each before the others
func _with_more(text: String) -> String:
	var csharp := "\nCrate = " in text
	for one: Array in [["first", "crate"], ["attic", "cave"]]:
		var before := '[ext_resource type="PackedScene" path="%s%s.tscn"' % [HERE, one[1]]
		text = text.replace(before, '[ext_resource type="PackedScene" path="%s%s.tscn" id="%s"]\n%s' % [HERE, one[0], one[0], before])
		var field: String = "\n%s = " % (one[1].capitalize() if csharp else one[1])
		text = text.replace(field, '\n%s = ExtResource("%s")%s' % [one[0].capitalize() if csharp else one[0], one[0], field])
	return text


# The rig saved as `text` and the game built, as the editor does it while the game plays
func _built(runner: PurrRunner, text: String) -> void:
	if failed != "":
		return
	var file := FileAccess.open(HERE + "rig.tscn", FileAccess.WRITE)
	file.store_string(text)
	file.close()
	ResourceLoader.load(HERE + "rig.tscn", "", ResourceLoader.CACHE_MODE_REPLACE)
	heard.clear()
	var build := PurrBuild.new()
	if not build.run(true):
		failed = "the build while the game ran failed: %s\n%s" % [build.diagnostics, build.output]
	await _until(func() -> bool: return "reloaded" in "\n".join(heard), "the match to take the build in")
	if failed == "" and "started over" in "\n".join(heard):
		failed = "the match started over"


func _things() -> Array:
	return root.find_children("*", "Node3D", true, false).filter(func(node: Node) -> bool: return node.scene_file_path.get_file() in ["crate.tscn", "gem.tscn"])


# How far the thing of the level that is open has counted
func _seen() -> int:
	for node in current_scene.find_children("*", "Node3D", true, false):
		if "seen" in node:
			return node.seen
		if "Seen" in node:
			return node.Seen
	return 0


func _write(runner: PurrRunner, path: String) -> void:
	var saved := runner.save_checkpoint() if failed == "" else PackedByteArray()
	if failed != "":
		return
	if saved.is_empty():
		failed = "the match couldn't be saved"
		return
	print("saved %s: %d bytes" % [path.get_file(), saved.size()])
	FileAccess.open(path, FileAccess.WRITE).store_buffer(saved)


func _loaded(runner: PurrRunner, path: String) -> void:
	await _until(func() -> bool: return runner.packet != null and current_scene != null, "a match to load it in")
	if failed == "" and not runner.load_checkpoint(FileAccess.get_file_as_bytes(path)):
		failed = "%s couldn't be loaded" % path


# Whether the things shown are of these scenes, this many each, and no others
func _shows(wanted: Dictionary) -> bool:
	return _shown() == wanted


func _shown() -> Dictionary:
	var out := {}
	for node in root.find_children("*", "Node3D", true, false):
		var scene := node.scene_file_path.get_file().get_basename()
		if scene in ["first", "crate", "gem"] and not node.is_queued_for_deletion():
			out[scene] = out.get(scene, 0) + 1
	return out


func _level(name: String) -> bool:
	return current_scene != null and current_scene.scene_file_path == HERE + name + ".tscn"


func _until(is_so: Callable, what: String) -> void:
	var end := Time.get_ticks_msec() + 20000
	while failed == "" and not is_so.call():
		if Time.get_ticks_msec() > end:
			failed = "waited 20 s for %s; %s is open and shows %s" % [what, current_scene.scene_file_path if current_scene else "nothing", _shown()]
		await process_frame
