## Runs the demo's main scene from the staged export (`-- --purr-folder <staged>`), as an exported game runs it: the
## game's library linked in where it is, nothing written beside it, the match playing.
extends SceneTree

var frames := 0


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	frames += 1
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if runner and runner.error == "" and tick < 60 and Time.get_ticks_msec() < 30000:
		return false
	var failures := PackedStringArray()
	var args := OS.get_cmdline_user_args()
	var folder: String = args[args.find("--purr-folder") + 1] if "--purr-folder" in args else ""
	if runner == null:
		failures.append("there's no Purr autoload")
	elif runner.error != "":
		failures.append("the exported game didn't run: " + runner.error)
	elif tick < 60:
		failures.append("the exported game's match didn't run: tick %d after %d frames" % [tick, frames])
	elif not runner.simulation.exported():
		failures.append("the game ran from %s as the editor's build, not as an export's (its game.<ext> linked in)" % folder)
	if folder == "" or runner == null or runner.game_folder() != folder:
		failures.append("the runner's folder is %s, and the test gave it %s" % [runner.game_folder() if runner else "", folder])
	if DirAccess.dir_exists_absolute(folder.path_join("loaded")):
		failures.append("the exported game wrote %s: an export's folder may not be written" % folder.path_join("loaded"))
	if Simulated.find_all(Player).size() != 1:
		failures.append("the solo player should have one body in the exported game, and has %d" % Simulated.find_all(Player).size())
	if failures.is_empty():
		print("ok: the exported game ran from %s to tick %d, linked in, writing nothing there" % [folder, tick])
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return false
