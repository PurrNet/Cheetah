## The developer pages' GDScript examples (docs/README.md): each folder is a project of one page's examples, as
## `node tools/docs.mjs --snippets godot <folder>` writes them, with an origins.json saying where each file's lines are
## in its page. Its simulated scripts (one that extends a simulated base, or another of its scripts that does) are
## lowered together with the project's InputMap, with no problem allowed, and the Purr they become is checked by purrc
## as a build checks it, with the packages it uses (`purrc --schedule`), so a core type error fails it too; a problem
## is said at the page's line.
extends SceneTree

const PurrSaid := preload("res://addons/purr/build/purr_said.gd")

func _initialize() -> void:
	# Only compile the snippets. This project has no built game for the autoload to open.
	var runner := root.get_node_or_null("Purr")
	if runner:
		runner.free()
	var args := OS.get_cmdline_user_args()
	if args.size() != 3:
		printerr("docs_snippets.gd -- <folder of the pages' examples> <purrc> <packages folder>")
		quit(2)
		return
	var dir: String = args[0]
	var purrc: String = args[1]
	var packages: String = args[2]
	var actions := {}
	for p in ProjectSettings.get_property_list():
		var name: String = p.name
		if name.begins_with("input/"):
			actions[name.substr(6)] = ProjectSettings.get_setting(name)
	var failed := 0
	var projects := DirAccess.get_directories_at(dir)
	for project in projects:
		var folder := dir.path_join(project)
		var origins: Array = JSON.parse_string(FileAccess.get_file_as_string(folder.path_join("origins.json")))
		# A page whose example spawns a scene has the scene beside its scripts (a `.tscn` block). run.cmake gives such a
		# page a project of its own, imported with the page's files at res://, so its scenes load as the build reads them
		var files := DirAccess.get_files_at(folder)
		var scenes := Array(files).filter(func(f): return f.get_extension() == "tscn")
		var scripts := []
		for file in files:
			if file.get_extension() == "gd":
				scripts.append({"path": "res://" + file, "text": FileAccess.get_file_as_string(folder.path_join(file))})
		var missing := scenes.filter(func(f): return not ResourceLoader.exists("res://" + f))
		if not missing.is_empty():
			failed += 1
			printerr("FAIL %s: its scenes (%s) aren't in this project; run.cmake (MODE=docs) runs such a page in a project of its own" % [project, ", ".join(missing)])
			continue
		var lower := PurrLower.new()
		lower.resource_scripts = PurrBuild.resource_scripts(scripts.map(func(s: Dictionary) -> Dictionary:
			return {"path": s.path, "text": s.text, "header": PurrGDParser.read_header(s.text)}))
		lower.resource_finder = func(types: Array, literal: Callable) -> PurrBuildResources: return PurrBuildResources.new(types, literal)
		for s in _simulated(scripts):
			if s.text.contains("\nextends SimulatedEvents") or s.text.begins_with("extends SimulatedEvents"):
				lower.events_scripts.append({"path": s.path, "text": s.text, "autoload": s.path.get_file().get_basename().to_pascal_case()})
		var simulated := _simulated(scripts).filter(func(s): return not s.text.contains("extends SimulatedEvents"))
		# Plain scripts can mark a static function for synchronous compilation.
		lower.plain_scripts = scripts.filter(func(s): return s not in simulated and s.text.contains("native"))
		if simulated.is_empty() and lower.events_scripts.is_empty():
			print("ok   %s (no simulated script)" % project)
			continue
		# ...and its `main.tscn`, if it has one, is the main scene, whose nodes are the match's from its start
		var main := []
		if not scenes.is_empty():
			var build := PurrBuild.new()
			var paths := PurrBuild._simulated_paths(simulated)
			lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, paths)
			lower.tile_sets_finder = PurrBuild.tile_sets
			if "main.tscn" in scenes:
				var root := (load("res://main.tscn") as PackedScene).instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
				build._walk(root, root, paths, main)
				root.free()
		lower.lower(simulated, main, actions, project)
		# A page with no scenes: a scene a script instantiates, which no scene of the page's has a root of, is the game's
		var errors := lower.errors.filter(func(e: Dictionary) -> bool: return not scenes.is_empty() or e.code != "PGD0063")
		# The pages show the attributes, and not the calls they replace
		errors.append_array(lower.warnings.filter(func(w: Dictionary) -> bool: return w.code == PurrGDUpgrade.CODE))
		if errors.is_empty() and lower.errors.is_empty():
			errors = _checked(lower, folder, purrc, packages)
		if errors.is_empty():
			print("ok   %s" % project)
			continue
		failed += 1
		printerr("FAIL %s" % project)
		for e in errors:
			printerr("    %s: %s %s" % [_place(origins, e.file, e.line), e.code, e.message])
	if projects.is_empty():
		printerr("FAIL: no examples in %s" % dir)
		failed += 1
	quit(1 if failed else 0)


# What purrc says of the Purr the scripts became, as a build checks it (with the packages it names, and in GDScript's words,
# which the map's host says), each problem at the script line it came from
func _checked(lower: PurrLower, folder: String, purrc: String, packages: String) -> Array:
	var game := folder.path_join("game.purr")
	var f := FileAccess.open(game, FileAccess.WRITE)
	f.store_string(lower.text)
	f.close()
	f = FileAccess.open(game + ".map", FileAccess.WRITE)
	f.store_string(PurrLineMap.text(lower.lines, lower.host_names(), lower.nothing))
	f.close()
	var files := PackedStringArray([game])
	if lower.resources.rows != null:   # what its code reads of the project's Resources, which a page has none of
		files.append(folder.path_join(PurrBuildResources.FILE))
		f = FileAccess.open(files[1], FileAccess.WRITE)
		f.store_string(lower.resources.rows.text(lower.resources.found.keys()))
		f.close()
	var ran := PurrSaid.run(purrc, files + PackedStringArray(["--schedule", "--packages", packages]))
	if ran.code == 0:
		return []
	var found := []
	for said: Dictionary in ran.messages:
		if said.severity == "error":
			var d := PurrSaid.problem(said, true)
			found.append({"file": d.file, "line": d.line, "code": "purrc", "message": "\n        ".join([d.message] + d.notes)})
	if found.is_empty():
		found.append({"file": game, "line": 0, "code": "purrc", "message": "purrc failed (%d) and said:\n%s" % [ran.code, ran.output]})
	return found


# The scripts that extend a simulated base, or one of these by its class_name, as far as the chain goes
func _simulated(scripts: Array) -> Array:
	# Every simulated base the lowering knows (characters, 2D, components), and systems, events and inputs
	var names: Array = PurrLower.BASES.keys()
	names.append_array(["SimulatedSystem", "SimulatedEvents", "SimulatedInput"])
	var found := []
	var grew := true
	while grew:
		grew = false
		for s in scripts:
			if s in found:
				continue
			var header := PurrGDParser.read_header(s.text)
			if header.extends in names:
				found.append(s)
				if header.name != "":
					names.append(header.name)
				grew = true
	return found


# A script's line, said at its page's line
func _place(origins: Array, file: String, line: int) -> String:
	for o in origins:
		if file.get_file() == String(o.name).get_file():
			return "%s:%d" % [o.page, int(o.first) + line - 1 - int(o.offset)]
	return "%s:%d" % [file, line]
