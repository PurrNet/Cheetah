## Runs DemoCSharp from the staged export folder (`-- --purr-folder <staged>`) and verifies
## simulation.exported() == true, ticks advance to 60+, 1 owned C# Player spawns, and no
## `loaded/` folder is written beside the export.
extends SceneTree

var frames := 0
var helper: Node


func _initialize() -> void:
	var hscript = load("res://tests/csharp/CSharpTestHelper.cs")
	if hscript != null:
		helper = Node.new()
		helper.set_script(hscript)
		root.add_child(helper)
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
		failures.append("missing Purr autoload")
	elif runner.error != "":
		failures.append("exported C# game failed: " + runner.error)
	elif tick < 60:
		failures.append("exported C# game did not reach tick 60 (tick=%d, frames=%d)" % [tick, frames])
	elif runner.simulation.dev_console("help", 0) != "" or "Arena_GivePoints" in runner.simulation.schema():
		failures.append("release export still has the dev console or its command")
	elif not runner.simulation.exported():
		failures.append("exported C# game did not report simulation.exported() == true")
	if folder == "" or runner == null or runner.game_folder() != folder:
		failures.append("runner.game_folder()=%s, expected %s" % [runner.game_folder() if runner else "", folder])
	if folder != "" and DirAccess.dir_exists_absolute(folder.path_join("loaded")):
		failures.append("exported C# game wrote %s (export folder must remain read-only)" % folder.path_join("loaded"))
	var mine := int(helper.call("OwnerPlayerCount")) if helper != null else 0
	if mine != 1:
		failures.append("expected 1 owned C# Player in exported game, got %d" % mine)

	if failures.is_empty():
		print("ok: exported C# game ran from %s to tick %d, exported()=true, 1 owned player, read-only folder intact" % [folder, tick])
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return true
