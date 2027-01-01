## Builds DemoCSharp as the editor does before Play (PurrBuild -> PurrBuildCSharp -> purr unity)
## and verifies zero errors/warnings, baked scene nodes, PackedScenes, and scene.purr.
extends SceneTree


func _initialize() -> void:
	var build := PurrBuild.new()
	var ok := build.run(true, false)
	for d in build.diagnostics + build.hints:
		(print if d.severity != "error" else printerr).call(PurrDock.line_of(d))
	if not ok:
		printerr("FAIL: DemoCSharp build failed; output:\n" + build.output)
		quit(1)
		return
	if not build.diagnostics.is_empty():
		printerr("FAIL: DemoCSharp built with %d diagnostics (expected 0)" % build.diagnostics.size())
		quit(1)
		return
	var lowered := FileAccess.get_file_as_string(PurrBuild.SOURCE.path_join("game.purr"))
	if not lowered.contains("Combat.CalculateDamage("):
		printerr("FAIL: the .NET demo's Damage handler lost the shared package call")
		quit(1)
		return
	var json_path := PurrBuild.OUT.path_join("godot.json")
	if not FileAccess.file_exists(json_path):
		printerr("FAIL: missing " + json_path)
		quit(1)
		return
	var data = JSON.parse_string(FileAccess.get_file_as_string(json_path))
	if typeof(data) != TYPE_DICTIONARY:
		printerr("FAIL: godot.json is not a dictionary")
		quit(1)
		return
	var nodes: Array = data.get("nodes", [])
	var scenes: Array = data.get("scenes", [])
	# Local contacts bind scriptless scenery after the six gameplay nodes and the four run.cmake adds.
	var paths := nodes.map(func(n): return n.path)
	if paths != ["Arena", "Target1", "Target2", "Target3", "Crate1", "Crate2",
			"HostsHunter", "GuestsHunter", "HostsBanner", "GuestsBanner", "Floor", "WallNorth", "WallSouth", "WallWest", "WallEast"]:
		printerr("FAIL: unexpected gameplay or contact bindings in arena.tscn: ", paths)
		quit(1)
		return
	if scenes.size() != 2:
		printerr("FAIL: expected 2 baked PackedScenes (player.tscn, bullet.tscn), got %d (%s)" % [scenes.size(), str(scenes)])
		quit(1)
		return
	for s in scenes:
		if str(s.get("path", "")) == "":
			printerr("FAIL: unresolved PackedScene in godot.json: %s" % str(scenes))
			quit(1)
			return
	var scene_purr := PurrBuild.SOURCE.path_join("scene.purr")
	if not FileAccess.file_exists(scene_purr):
		printerr("FAIL: missing baked " + scene_purr)
		quit(1)
		return
	print("built C# demo: %d bound nodes, %d PackedScenes (%s)" % [
		nodes.size(), scenes.size(), ", ".join(scenes.map(func(s): return str(s.get("path", ""))))])
	quit(0)
