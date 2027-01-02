## Lowers a Godot 4 .NET project's C# simulated scripts to Purr via `purr-cs --host godot`,
## bakes `main.tscn` and referenced `PackedScene`s into `scene.purr` + `godot.json`, and writes
## `game.purr` and `game.purr.map` so PurrBuild and PurrRunner work end-to-end.
@tool
class_name PurrBuildCSharp
extends RefCounted

const CS_SIMULATED := "(?m):\\s*(SimulatedIdentity|SimulatedIdentity2D|SimulatedComponent|SimulatedRigidBody3D|SimulatedVehicleBody3D|SimulatedStaticBody3D|SimulatedAnimatableBody3D|SimulatedCharacterBody3D|SimulatedArea3D|SimulatedRigidBody2D|SimulatedStaticBody2D|SimulatedAnimatableBody2D|SimulatedCharacterBody2D|SimulatedArea2D)\\b|\\[(Simulate|On<|Command|View|Native|Worker)\\b"

var diagnostics: Array[Dictionary] = []
var output := ""
var _compiled := []   # what compile_scripts was called with
var _kept: Variant = null   # whose angles the bake found the match keeps, null before it has
var _lower_again := false   # ...which isn't what the C# was lowered with
var _animators := {}   # The animators of the match by their controllers' names (PurrBuildAnimator.apart)
var _unmet := {}   # [class, field]: what's said of a `GetNodeOrNull` that finds none in the scenes so far; {} once one has


## Locates the purr-cs executable or DLL: Editor Settings > Cheetah > Purr CS Path, PURR_CS env,
## beside purr_path (every purr archive has bin/purr-cs.dll), or on PATH. Returns "" when not found.
static func find_purr_cs(purr_path: String) -> String:
	if Engine.is_editor_hint() and EditorInterface.get_editor_settings().has_setting("cheetah/purr_cs_path"):
		var set: String = EditorInterface.get_editor_settings().get_setting("cheetah/purr_cs_path")
		if set != "" and FileAccess.file_exists(set):
			return set
	var env := OS.get_environment("PURR_CS")
	if env != "" and FileAccess.file_exists(env):
		return env
	var exe := "purr-cs.exe" if OS.get_name() == "Windows" else "purr-cs"
	if purr_path != "":
		var beside := purr_path.get_base_dir()
		for cand in [beside.path_join(exe), beside.path_join("purr-cs.dll")]:
			if FileAccess.file_exists(cand):
				return cand
	for dir in OS.get_environment("PATH").split(";" if OS.get_name() == "Windows" else ":", false):
		var p := dir.path_join(exe)
		if FileAccess.file_exists(p):
			return p
	return ""


## What to do when purr-cs isn't found for the purr at `purr_path`: where it's looked for, and how to get it
static func missing_purr_cs(purr_path: String) -> String:
	var where := ("beside purr in " + purr_path.get_base_dir()) if purr_path != "" else "beside purr"
	return ("Purr: purr-cs, which lowers simulated C#, isn't %s: every purr archive has it there as bin/purr-cs.dll, run with "
		+ "your .NET SDK's dotnet. A purr without it is an older one: update the addon (PurrNet Packages) so it fetches its own "
		+ "purr, or point Editor Settings > Cheetah > Purr Path at a newer purr. Or name a purr-cs.dll yourself: Editor Settings "
		+ "> Cheetah > Purr CS Path in the editor, the PURR_CS environment variable outside it.") % where


## Returns all project .cs files (outside addons/, .godot/, bin/, obj/) that contain simulated code.
static func find_scripts(dir := "res://") -> PackedStringArray:
	var out := PackedStringArray()
	var re := RegEx.create_from_string(CS_SIMULATED)
	_walk_cs(dir, re, out)
	return out


static func _walk_cs(dir: String, re: RegEx, out: PackedStringArray) -> void:
	var d := DirAccess.open(dir)
	if d == null:
		return
	for sub in d.get_directories():
		if sub.begins_with(".") or sub == "bin" or sub == "obj" or (dir == "res://" and sub == "addons") or d.is_link(sub):
			continue
		_walk_cs(dir.path_join(sub), re, out)
	for file in d.get_files():
		if file.get_extension() == "cs":
			var path := dir.path_join(file)
			if re == null or re.search(FileAccess.get_file_as_string(path)):
				out.append(path)


## Locates the real GodotSharp.dll for this Godot 4 .NET project so purr-cs compiles plain Godot UI/view scripts
## against the real Godot API instead of minimal stubs.
static func _find_godot_sharp(root: String) -> String:
	var cands := [
		root.path_join(".godot/mono/temp/bin/Debug/GodotSharp.dll"),
		root.path_join(".godot/mono/temp/bin/ExportDebug/GodotSharp.dll"),
		root.path_join(".godot/mono/temp/bin/Release/GodotSharp.dll"),
		OS.get_executable_path().get_base_dir().path_join("GodotSharp/Api/Debug/GodotSharp.dll"),
		OS.get_executable_path().get_base_dir().path_join("GodotSharp/Api/Release/GodotSharp.dll"),
	]
	for p in cands:
		if FileAccess.file_exists(p):
			return p
	return ""


## The assembly Godot builds from the project's C# and loads: Project Settings > Dotnet > Project > Assembly Name,
## the project's own `.csproj` where that is empty, then the project's name (as Godot names the solution it makes)
static func assembly_name(root: String) -> String:
	var set_name := str(ProjectSettings.get_setting("dotnet/project/assembly_name", ""))
	if set_name != "":
		return set_name
	var projects := PackedStringArray()
	for file in DirAccess.get_files_at(root):
		if file.get_extension() == "csproj":
			projects.append(file.get_basename())
	if projects.size() == 1:
		# Its <AssemblyName>, which names the assembly over the file's name
		var text := FileAccess.get_file_as_string(root.path_join(projects[0] + ".csproj"))
		var named := RegEx.create_from_string("<AssemblyName>\\s*([^<]*?)\\s*</AssemblyName>").search(text)
		if named != null and named.get_string(1) != "" and not named.get_string(1).contains("$("):
			return named.get_string(1)
		return projects[0]
	return str(ProjectSettings.get_setting("application/config/name", ""))


## Locates the project's built PurrNet.Cheetah.Godot.Api.dll (compiled against the real GodotSharp.dll).
static func _find_godot_api(root: String) -> String:
	var cands := [
		root.path_join(".godot/mono/temp/bin/Debug/PurrNet.Cheetah.Godot.Api.dll"),
		root.path_join("addons/purr/csharp/bin/Debug/net8.0/PurrNet.Cheetah.Godot.Api.dll"),
		root.path_join("addons/purr/csharp/bin/Release/net8.0/PurrNet.Cheetah.Godot.Api.dll"),
	]
	for p in cands:
		if FileAccess.file_exists(p):
			return p
	return ""


# Roslyn runs on a worker on external saves. The main thread resolves editor settings first
# and reads the scene only after the subprocess has completed.
## `purr_path` is the purr it goes with, named in the message when purr-cs is missing (passed in: this script names no
## PurrBuild, which names it, so neither is kept alive by the other at exit)
func compile_scripts(purr_cs: String, purr_path: String, out_dir: String, src_dir: String) -> bool:
	diagnostics.clear()
	_animators.clear()
	output = ""
	_plain = _plain_before(out_dir)
	if purr_cs == "":
		diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "",
			"message": missing_purr_cs(purr_path), "notes": []})
		return false
	_compiled = [purr_cs, purr_path, out_dir, src_dir]
	var root := ProjectSettings.globalize_path("res://")
	var src_abs := ProjectSettings.globalize_path(src_dir)
	var out_abs := ProjectSettings.globalize_path(out_dir)
	DirAccess.make_dir_recursive_absolute(src_abs)
	DirAccess.make_dir_recursive_absolute(out_abs)
	var game_purr := src_abs.path_join("game.purr")
	var line_map := src_abs.path_join("game.purr.map")
	var manifest_path := out_abs.path_join("godot_csharp.json")
	var args := PackedStringArray()
	var cmd := purr_cs
	if purr_cs.ends_with(".dll"):
		cmd = "dotnet"
		args.append(purr_cs)
	args.append_array(PackedStringArray([
		"--host", "godot",
		root,
		"-o", game_purr,
		"--line-map", line_map,
		"--godot-manifest", manifest_path,
	]))
	# Whose angles the match keeps, as this build found, or the last one: the bake lowers them again where it finds others
	var kept: Array = _kept if _kept != null else _manifest(out_dir).get("angles", {}).get("kept", [])
	if not kept.is_empty():
		args.append_array(PackedStringArray(["--godot-angles", ",".join(kept)]))
	# The scripts are lowered as the assembly Godot loads: a [ViewCall]'s number says its assembly, its class and its
	# name, and the part the C# build writes of the class has the same only when the two are one assembly
	var assembly := assembly_name(root)
	if assembly != "":
		args.append_array(PackedStringArray(["--assembly", assembly]))
	if not _plain.is_empty():
		args.append_array(PackedStringArray(["--plain-parents", ",".join(PackedStringArray(["*"] + _plain.keys().filter(func(c: String) -> bool: return c != "")))]))
	var sharp := _find_godot_sharp(root)
	if sharp != "":
		args.append_array(PackedStringArray(["--godot-sharp", sharp]))
	var api := _find_godot_api(root)
	if api != "":
		args.append_array(PackedStringArray(["--godot-api", api]))
	var res := PurrBuild.Said.run(cmd, args)
	# The archive's purr-cs.dll is compiled ahead for its system, and a `dotnet` of another CPU (an Arm Windows' own,
	# beside an x64 purr) refuses to load it: that one runs the same as IL
	var any := purr_cs.get_base_dir().path_join("purr-cs-any/purr-cs.dll")
	if res.code != 0 and _of_another_cpu(res.output) and FileAccess.file_exists(any):
		args[0] = any
		res = PurrBuild.Said.run(cmd, args)
	return _compiler_result(res, cmd)


# `dotnet` naming purr-cs itself as what it couldn't load: by its name, and from .NET 10 on by its file's path
static func _of_another_cpu(said: String) -> bool:
	return RegEx.create_from_string("Could not load file or assembly '([^\\n]*[\\\\/])?purr-cs(,|\\.dll')").search(said) != null


func _compiler_result(res: Dictionary, cmd: String) -> bool:
	output = res.output
	for said in res.messages:
		diagnostics.append(PurrBuild.Said.problem(said, false))
	if res.code == -1:
		diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "",
			"message": "Purr: couldn't start %s%s to compile C# scripts. purr-cs runs on .NET 8 or newer: install the .NET SDK (as Godot's C# needs), make sure `dotnet` is on PATH, restart Godot and build again." % [cmd, PurrBuild.Said.because(res.get("why", ""))], "notes": []})
		return false
	if res.code != 0:
		if not diagnostics.any(func(d: Dictionary) -> bool: return d.severity == "error"):
			diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "",
				"message": "Purr: purr-cs failed with code %d:\n%s" % [res.code, output.strip_edges()], "notes": []})
		return false
	return true


# The classes that have nodes under plain ones, and whose code asks for their place there (PurrLowerPlain): the scripts are
# compiled with them, as the last bake found them, and once more where this one finds others
static var _plain := {}
static var _found := {}
static var _asks_places := {}
static var _reached := []   # the paths that code finds nodes by from the scene's root: [{path, file, line, type}]
static var _put_beside := {}


static func _plain_file(out_dir: String) -> String:
	return out_dir.path_join("plain_parents.json")


static func _plain_before(out_dir: String) -> Dictionary:
	var said: Variant = JSON.parse_string(FileAccess.get_file_as_string(_plain_file(out_dir))) if FileAccess.file_exists(_plain_file(out_dir)) else null
	return said if said is Dictionary else {}


# What purr-cs said of the game beside its Purr, {} before there is any
static func _manifest(out_dir: String) -> Dictionary:
	var path := out_dir.path_join("godot_csharp.json")
	var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(path)) if FileAccess.file_exists(path) else null
	return parsed if parsed is Dictionary else {}


# `data`: the objects that GDScript is given of the match's values, by the .purr files' types (PurrData)
func bake(out_dir: String, src_dir: String, data := {}) -> bool:
	if not _bake(out_dir, src_dir, data):
		return false
	if _found.size() == _plain.size() and _found.has_all(_plain.keys()):
		return true
	if _found.is_empty():
		DirAccess.remove_absolute(_plain_file(out_dir))
	elif not _write_out(_plain_file(out_dir), JSON.stringify(_found)):
		return false
	return compile_scripts.callv(_compiled) and _bake(out_dir, src_dir, data)


func _bake(out_dir: String, src_dir: String, data: Dictionary) -> bool:
	var game_purr := src_dir.path_join("game.purr")
	var scene_purr := src_dir.path_join("scene.purr")
	# purr adds the built-in packages the match names; an older version of the addon listed them here
	if FileAccess.file_exists(src_dir.path_join("purr.packages")):
		DirAccess.remove_absolute(src_dir.path_join("purr.packages"))
	var manifest := _manifest(out_dir)
	var game_text := FileAccess.get_file_as_string(game_purr) if FileAccess.file_exists(game_purr) else ""
	_asks_places = _set_of(manifest.get("places", []))
	_reached = manifest.get("reached", [])
	_put_beside = _set_of(manifest.get("beside", []))
	_found = {}
	_level_text = ""
	_turns = false
	_gives = false
	_parts_hold = false
	_src_dir = src_dir
	_node_ids.clear()
	_ids_taken.clear()
	var said := _errors()
	var identities: Dictionary = manifest.get("identities", {})
	var shapes: Array = identities.get("shapes", [])
	_resources = PurrBuildResources.new(identities.get("data", []), func(value: Variant, shape: int) -> String: return _purr_literal(value, shape, shapes))
	_resources.find()
	var godot_json := _bake_scenes(manifest, game_text, scene_purr)
	var resources := _resources
	_resources = null   # (it holds the game's scripts)
	diagnostics.append_array(resources.problems + resources.missing(manifest.get("rows", [])))
	if _errors() > said:
		return false
	var rows_purr := src_dir.path_join(PurrBuildResources.FILE)
	if resources.paths.is_empty():
		_remove_if_exists(rows_purr)
	else:
		godot_json["rows"] = resources.paths
		godot_json["rows_loaded"] = resources.loaded(manifest.get("rows", []), manifest.get("rowsFound", []))
		if not _write_out(rows_purr, resources.text(manifest.get("rowsFound", []))):
			return false
	if _lower_again:   # with the angles kept that its scenes need (_angles_kept)
		_lower_again = false
		return compile_scripts.callv(_compiled) and _bake(out_dir, src_dir, data)
	# A project containing only native methods has no simulation scene to bake.
	if (game_text.contains("[Native]") or game_text.contains("local worker ")) and not FileAccess.file_exists(scene_purr) and not RegEx.create_from_string("(?m)^scene\\s+").search(game_text):
		if not _write_out(scene_purr, "scene Main { }\n"):
			return false
	var fitted := _level_text if _level_text != "" else game_text
	if _turns:
		godot_json["turns"] = true
		fitted = PurrLowerOff.into(fitted, manifest.identities.identities.map(func(ident: Dictionary) -> String: return str(ident.name)))
	if fitted != game_text:
		if not _write_out(game_purr, fitted):
			return false
	godot_json["physics"] = str(manifest.get("physics", "none"))
	if manifest.has("identities"):
		godot_json["identities"] = manifest["identities"]
	# What the runner works out of the player's camera and pointer each frame (Lowerer.Identity.Screen.Godot)
	if manifest.has("screen"):
		godot_json["screen"] = manifest["screen"]
	# ...and asks Godot's Input of the Input Map's actions (Lowerer.Godot.InputMap)
	if manifest.has("actions"):
		godot_json["actions"] = manifest["actions"]
	godot_json["removed"] = PurrBuild.removed_in(game_text, godot_json)

	if not data.is_empty():
		godot_json["data"] = data
	return _write_out(out_dir.path_join("godot.json"), JSON.stringify(godot_json, "  "))


static func _set_of(names: Array) -> Dictionary:
	var out := {}
	for name: String in names:
		out[name] = true
	return out


func _errors() -> int:
	return diagnostics.filter(func(d: Dictionary) -> bool: return d.severity == "error").size()


# Each thing once: a scene that several classes make is read for each
func _say(one: Dictionary) -> void:
	if not diagnostics.has(one):
		diagnostics.append(one)


# Writes one of the build's files; where it can't, says which and why (the build then stops, rather than going on with
# the last one). One whose bytes are `text`'s is left alone: purr knows an unchanged game by its files' times
func _write_out(path: String, text: String) -> bool:
	if FileAccess.file_exists(path) and FileAccess.get_file_as_bytes(path) == text.to_utf8_buffer():
		return true
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "",
			"message": "Purr: couldn't write %s (%s). Close what has it open, and build again." % [path, error_string(FileAccess.get_open_error())], "notes": []})
		return false
	f.store_string(text)
	var err := f.get_error()
	f.close()
	if err != OK:
		diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "",
			"message": "Purr: couldn't write all of %s (%s). Check the disk has room, and build again." % [path, error_string(err)], "notes": []})
		return false
	return true


static func _component(name: String, fields: Dictionary) -> String:
	var parts := PackedStringArray()
	for field in fields:
		parts.append("%s = %s" % [field, fields[field]])
	return "%s { %s }" % [name, ", ".join(parts)] if not parts.is_empty() else "%s { }" % name


# ---------------------------------------------------------------------------
# Scene-tree & PackedScene baking for Godot C# SimulatedIdentity nodes

# A simulated node's components, its class's and each it derives from (the first one first): each one's name, what the
# Inspector sets of its fields as Purr (`fields`), the nodes dragged into them (`links`: a node, or an Array), the
# PackedScenes code changes the scene to (`scenes`: their paths), those it makes (`makes`: field -> their paths, each a prefab
# by the name PurrLowerScene.prefab_of gives it), and what it requires
static func _chain_components(node: Node, ident: Dictionary, by_name: Dictionary, shapes: Array) -> Array:
	var has := {}
	for p in node.get_property_list():
		if (int(p.usage) & PROPERTY_USAGE_SCRIPT_VARIABLE) != 0 or (int(p.usage) & PROPERTY_USAGE_STORAGE) != 0:
			has[str(p.name)] = true
	var out := []
	var seen := {}
	var of := ident
	while not of.is_empty():
		var fields := {}
		var typed := {}   # what an animation can set, [Export] or not (_typed)
		var links := {}
		var empty_slots := []
		var makes := {}
		var purrs := PurrSchema.node_component("res://" + str(of.get("file", ""))) != ""
		var own := {}
		for f in of.get("fields", []) if purrs else []:
			own[f.name] = true
		for f in of.get("fields", []):
			if typeof(f) != TYPE_DICTIONARY:
				continue
			var name := str(f.get("name", ""))
			if str(f.get("kind", "")) == "state":
				var its := _typed(name, name, int(f.get("shape", -1)), shapes, purrs)
				typed.merge(its, its.has(name))
			if purrs and int(f.shape) >= 0 and shapes[int(f.shape)].form == "struct":
				var said := _struct_literal(node, name, int(f.shape), shapes, own)
				if said != "":
					fields[name] = said
				continue
			# A .purr component's field that Godot has no [Export] for is a property beside it: `target_`, a Node
			var held := name + "_" if purrs and not has.has(name) and not own.has(name + "_") else name
			if not has.has(held):
				continue
			var val = node.get(held)
			if str(f.get("kind", "")) == "prefab":
				makes[name] = _scenes_in(val)
			elif str(f.get("kind", "")) != "state":
				continue
			if val == null and (f.get("serialized", false) or held != name):
				var shape := int(f.get("shape", -1))
				if shape >= 0 and shape < shapes.size() and shapes[shape].get("form", "") == "entity":
					empty_slots.append(held)
			# An array of nodes may have empty slots: each is the null entity, so the others keep their index
			if val is Node or val is Array and val.any(func(v) -> bool: return v is Node) and val.all(func(v) -> bool: return v is Node or v == null):
				links[name] = val
				continue
			var lit := _purr_literal(val, int(f.get("shape", -1)), shapes)
			if lit != "":
				fields[name] = lit
		# The collision shapes its code finds by a path, `GetNode<CollisionShape3D>("Door")` (Lowerer.Godot.Shapes.cs)
		var lost := []
		for s: Dictionary in of.get("shapes", []):
			var found := node.get_node_or_null(NodePath(str(s.path)))
			if found is CollisionShape3D or found is CollisionShape2D or found is CollisionPolygon2D:
				links[str(s.name)] = found
			else:
				lost.append(s)
		# ...and the rays (Lowerer.Godot.Rays.cs), and the obstacles, the regions and the links (Lowerer.Godot.Obstacles.cs)
		var lost_rays := []
		for r: Dictionary in of.get("rays", []):
			var found := node.get_node_or_null(NodePath(str(r.path)))
			if found.is_class(r.type) if found != null and r.has("type") else found is RayCast3D or found is RayCast2D:
				links[str(r.name)] = found
			else:
				lost_rays.append(r)
		# ...and any other node (PurrLowerNode)
		var lost_nodes := []
		for f: Dictionary in of.get("found", []):
			var found := node.get_node_or_null(NodePath(str(f.path)))
			if found != null and _is_named(found, str(f.type)):
				links[str(f.name)] = found
			elif found != null or not f.get("maybe", false):
				lost_nodes.append(f.merged({"is": _class_named(found)} if found != null else {}))
			else:
				lost_nodes.append(f)
		out.push_front({"class": str(of.get("name", "")), "fields": fields, "typed": typed, "links": links, "makes": makes, "requires": of.get("requires", []), "of_body": of.get("body", false)})
		if not empty_slots.is_empty():
			out[0]["empty_slots"] = empty_slots
		if not lost.is_empty():
			out[0]["lost_shapes"] = lost
		if not lost_rays.is_empty():
			out[0]["lost_rays"] = lost_rays
		if not lost_nodes.is_empty():
			out[0]["lost_nodes"] = lost_nodes
		var base := str(of.get("base", ""))
		if base == "" or seen.has(base):
			break
		seen[base] = true
		of = by_name.get(base, by_name.get(base.get_slice(".", base.get_slice_count(".") - 1), {}))
	return out


# The paths of the scenes in a field's value: one, or those of a list
static func _scenes_in(val: Variant) -> PackedStringArray:
	if val is Array:
		var out := PackedStringArray()
		for one in val:
			out.append_array(_scenes_in(one))
		return out
	return [val.resource_path] if val is PackedScene and val.resource_path != "" else []


func _check_unresolved_links(packed: PackedScene, nodes: Array) -> void:
	var slots := {}
	for n in nodes:
		for holder in [n] + n.get("components", []):
			for comp in holder.chain_comps:
				for name in comp.get("empty_slots", []):
					if not slots.has(holder.path):
						slots[holder.path] = {}
					slots[holder.path][name] = comp["class"]
	if slots.is_empty():
		return
	for link in _build().unresolved_links(packed, slots):
		var owner: String = slots[link.path][link.field]
		diagnostics.append({"file": packed.resource_path, "line": 0, "col": 0, "severity": "error", "code": "PGD0106",
			"message": PurrLower.unresolved_link_message(owner, link.field, link.path, link.target), "notes": []})


# The signals that a scene connects in the editor to a method which changes the match (`changes`, what purr-cs lists of
# each class), or to a [Command], which only a call in C# sends
static func wired_problems(changes: Array, by_path: Dictionary) -> Array[Dictionary]:
	var of := {}      # "<class> <method>" -> what is listed of it
	var names := {}
	for one in changes:
		of["%s %s" % [one["class"], one.method]] = one
		names[one.method] = true
	var scenes := []
	if not names.is_empty():
		PurrBuild._scene_files("res://", scenes)
	return PurrBuild.Wired.problems(scenes, names, "PCS0506", func(file: String, name: String, _sig: String, _own: bool) -> String:
		var one: Dictionary = of.get("%s %s" % [by_path.get(file.to_lower(), {}).get("class", ""), name], {})
		if one.is_empty():
			return ""
		var at := "%s line %d" % [str(one.file).get_file(), int(one.line)]
		if one.get("sent", false):
			return "`%s` (%s), a [Command], which Godot then calls on this machine without sending it. Connect a method that calls `%s(...)`: that sends it." % [name, at, name]
		return "`%s` (%s), which changes simulation state, and it calls it on this machine only. " % [name, at] \
			+ (("Make `%s` a [Command], and connect a method that calls it." if one.get("command", false)
				else "Connect a method that calls a [Command], and call `%s` in the command.") % name))


func _bake_scenes(manifest: Dictionary, game_text: String, scene_purr_path: String) -> Dictionary:
	var main_path: String = PurrLower.main_scene_path()
	var godot_json := {
		"scene": main_path,
		"host": "godot-csharp",
		"nodes": [],
		"scenes": [],
		"components": [],
		"views": {},
		"events": [],
	}
	var idents_root = manifest.get("identities", {})
	var ident_list: Array = idents_root.get("identities", []) if typeof(idents_root) == TYPE_DICTIONARY else []
	_navigation = PurrBuildNavigation.new()
	_tiles = PurrBuildTiles.new()
	_tiles.used = typeof(idents_root) == TYPE_DICTIONARY and idents_root.has("tiles")
	if _tiles.used:
		_tiles.ask(idents_root.tiles, _build().tile_sets)
	var classes_met := {}   # the classes the nodes of the match's scenes are, with those they extend
	_navigation.walks = typeof(idents_root) == TYPE_DICTIONARY and idents_root.get("navigation_agents", false)
	for by: Variant in idents_root.get("navigation_ground", []) if typeof(idents_root) == TYPE_DICTIONARY else []:
		_navigation.grounds[by if by != null else ""] = true
	_navigation.asked = _navigation.walks or typeof(idents_root) == TYPE_DICTIONARY and not idents_root.get("navigation", []).is_empty()
	_navigation.classes_on = _classes_on
	_navigation.velocities = _velocities(idents_root)
	if typeof(idents_root) == TYPE_DICTIONARY:
		for type: String in idents_root.get("navigation_named", []):
			_navigation.named[type] = true
		for field: String in idents_root.get("navigation_changes", []):
			_navigation.changes[field] = true
		_navigation.avoids_set = idents_root.get("navigation_avoids", false)
		_navigation.layers_set = idents_root.get("navigation_layers", false) or not idents_root.get("navigation", []).is_empty()
	_navigation.links_on = _links_on
	for ident: Dictionary in ident_list.filter(func(one: Variant) -> bool: return typeof(one) == TYPE_DICTIONARY):
		if PurrBuildNavigation.AGENT in ident.get("requires", []):
			_navigation.askers[str(ident.get("name", ""))] = "whose code uses its PurrNavigationAgent3D"
	if ident_list.is_empty():
		_remove_if_exists(scene_purr_path)
		_remove_if_exists(scene_purr_path.get_base_dir().path_join(PurrBuildAnimator.FILE))
		_write_navigation(idents_root, scene_purr_path, classes_met)
		return godot_json

	var by_path := {}   # lowercase "res://..." -> ident dict
	var by_name := {}   # class name -> ident dict
	var heard_events := []
	var heard_seen := {}
	for ident in ident_list:
		if typeof(ident) != TYPE_DICTIONARY:
			continue
		var cname: String = str(ident.get("name", ""))
		var rel: String = str(ident.get("file", "")).replace("\\", "/")
		if cname != "":
			by_name[cname] = ident
		if rel != "":
			var rpath := ("res://" + rel.trim_prefix("/")).to_lower()
			by_path[rpath] = ident
		for v in ident.get("views", []):
			if typeof(v) == TYPE_DICTIONARY and str(v.get("kind", "")) == "heard":
				var ev: String = str(v.get("event", ""))
				if ev != "" and not heard_seen.has(ev):
					heard_seen[ev] = true
					heard_events.append(ev)
	# Also expose all game-declared IEvent structs so PurrEvents.Subscribe<T>() works even without [On<T>, Local]
	for ce in idents_root.get("clipEvents", []):
		if typeof(ce) == TYPE_DICTIONARY:
			var ev_t: String = str(ce.get("type", ""))
			if ev_t != "" and not heard_seen.has(ev_t):
				heard_seen[ev_t] = true
				heard_events.append(ev_t)

	diagnostics.append_array(wired_problems(idents_root.get("changes", []), by_path))
	if main_path == "" or not ResourceLoader.exists(main_path):
		_remove_if_exists(scene_purr_path)
		return godot_json

	var packed := load(main_path) as PackedScene
	if packed == null:
		_remove_if_exists(scene_purr_path)
		return godot_json

	var shapes: Array = idents_root.get("shapes", []) if typeof(idents_root) == TYPE_DICTIONARY else []
	_rays_asked = PurrLowerRay.asked_in(game_text)
	_ticks = _ticks_of(game_text)
	var moves := PurrLowerCarried.moves(game_text)
	_gives = moves.gives
	_navigation.moves = moves
	var level_paths := {}     # the path of each scene code changes to: true
	for path in manifest.get("levels", []):
		level_paths[str(path)] = true
	_level_fields = {}
	for its: Dictionary in manifest.get("prefabFields", []):
		if its.has("level"):
			_level_fields["%s.%s" % [its["class"], its.field]] = its.level
	var made := {}            # the path of each scene code makes, in the order they're numbered: true
	for path in manifest.get("loaded", []):
		made[str(path)] = true
	var holds := {}           # "Class.Field" of each field code makes scenes from -> [[the node's path, its scene's file, what's in it], ...]
	var scene_nodes := []     # described simulated C# nodes in main.tscn
	var fixed_nodes := []     # described static scenery bodies in main.tscn
	var joint_nodes := []     # described Joint3D nodes in main.tscn
	PurrBuild.EditorThread.run(func() -> void:
		var root := packed.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
		if root != null:
			_read_scene(root, by_path, by_name, shapes, scene_nodes, fixed_nodes, joint_nodes)
			_scenes_held(root, scene_nodes, level_paths, made, holds)
			_check_unresolved_links(packed, scene_nodes)
			_link_shapes(scene_nodes + fixed_nodes, main_path, true)
			_link_rays(root, scene_nodes, fixed_nodes, main_path)
			_build().free_instance(root))
	_settle(scene_nodes, fixed_nodes, {}, moves, main_path)
	_navigation.settle(main_path, scene_nodes + fixed_nodes)

	var in_scenes: Array[Array] = [scene_nodes + fixed_nodes]
	# A plain menu can open any gameplay level. A data-only game may declare Main itself.
	_menu = false
	if scene_nodes.is_empty() and RegEx.create_from_string("\\bscene\\s+Main\\b").search(game_text) == null:
		for path in _level_scenes(by_path, by_name):
			if path != main_path:
				level_paths[path] = true
				_menu = true
		if _menu:
			godot_json.menu = true
	# Those that a path worked out as the game runs may name: each of the project's with a class at its root that code makes one as
	var found := _found_scenes(manifest.get("finds", []), by_name)
	_named_scenes = _set_of(found)
	# ...and those of the classes whose scenes code asks for (Match.Scenes)
	_listed_scenes = {}
	for cls: String in manifest.get("lists", []):
		_listed_scenes[cls] = _set_of(_found_scenes([cls], by_name))
		found.append_array(_listed_scenes[cls].keys().filter(func(path: String) -> bool: return not path in found))
	found.sort()   # in one order on every machine
	var finds := manifest.has("finds") or not _listed_scenes.is_empty()
	if finds:
		godot_json.finds = true
	var late := {}   # Those of them that nothing else names, which the runner loads as they're first made
	if scene_nodes.is_empty() and not _names_scenes(game_text) and not _menu and not finds:
		if not _angles_kept(manifest, by_name, in_scenes, []):
			return godot_json
		_remove_if_exists(scene_purr_path)
		_write_navigation(idents_root, scene_purr_path, classes_met)
		return godot_json

	# The scenes code makes: those in the fields it makes one from, those it loads by a path, and those of the player spawners; of
	# the match's scenes, and of each scene it makes in turn. A field that holds a scene to change to may be in any too
	var resolved_scenes := []   # [{path, class, body, scale, fields, flat}], a scene's place its number (GodotScene)
	var described := {}
	var level_scenes_read := {}
	var named := {}   # the scenes code changes to by a path, which holds no value of theirs
	for m in LEVEL_CALLS.search_all(game_text):
		named[m.get_string(1).c_unescape()] = true
	# A path worked out as the game runs may be to any level of the project
	if RegEx.create_from_string("Godot\\.Levels\\.Named\\((?!\")").search(game_text) != null:
		for path: String in _level_scenes(by_path, by_name):
			named[path] = true
	var progress := true
	while progress:
		progress = false
		_resources_hold(level_paths, made, holds)
		for path: String in named.keys() + level_paths.keys():
			if path == main_path or level_scenes_read.has(path) or not ResourceLoader.exists(path):
				continue
			level_scenes_read[path] = true
			progress = true
			var level := load(path) as PackedScene
			if level == null:
				continue
			PurrBuild.EditorThread.run(func() -> void:
				var level_root := level.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
				if level_root == null:
					return
				var level_nodes := []
				_read_scene(level_root, by_path, by_name, shapes, level_nodes, [], [], true)
				_scenes_held(level_root, level_nodes, level_paths, made, holds)
				_build().free_instance(level_root))
		for path: String in made.keys():
			if described.has(path):
				continue
			described[path] = true
			progress = true
			if not ResourceLoader.exists(path) or not load(path) is PackedScene:
				_scene_problem(game_text, path, "There's no scene at `%s` to instantiate. Save the scene there, or name one the project has (paths start with res:// and keep the file's case)." % path)
				continue
			var said := diagnostics.size()
			var sdesc := _made_scene(path, by_path, by_name, shapes, moves, level_paths, made, holds)
			if late.has(path) and _let_off(sdesc, said, by_name):
				_named_scenes.erase(path)
				continue
			var parts := _parts_shown(sdesc.nodes)
			_bind_contact_bodies(parts, sdesc.fixed, heard_events)
			sdesc["shape_parts"] = _shapes_shown(parts, [{"path": ".", "body": sdesc.body}] + sdesc.nodes + sdesc.fixed)
			sdesc["shown"] = parts
			resolved_scenes.append(sdesc)
			godot_json["scenes"].append({
				"path": sdesc.path,
				"class": sdesc["class"],
				"scale": _scale_shown(sdesc.scale),
				"parts": parts,
				"components": _scene_components(sdesc),
			})
			if finds:
				godot_json["scenes"][-1]["of"] = _chain_of(sdesc["class"], by_name)
			if late.has(path):
				godot_json["scenes"][-1].merge({"found": true, "scripts": _build()._scripts_in(load(path))})
		if not progress and not found.is_empty():
			for path: String in found:
				if not made.has(path):
					late[path] = true
					made[path] = true
			found = []
			progress = true
	_check_loaded(manifest.get("loadedAs", []), resolved_scenes)
	_check_made(manifest.get("prefabFields", []), holds, resolved_scenes, func() -> String:
		return PurrBuild.outside_match(_level_scenes(by_path, by_name), main_path, level_scenes_read.keys(), CHANGE))

	# The scenes simulated code changes to (SceneLoads): the main scene first
	var levels := _levels_of(game_text, main_path, level_paths.keys(), by_path, by_name, shapes)
	if levels.is_empty() and _names_scenes(game_text):
		return godot_json   # what's wrong is said
	for k in range(1, levels.size()):
		_settle(levels[k].nodes, levels[k].fixed, {}, moves, levels[k].path)
		_navigation.settle(levels[k].path, levels[k].nodes + levels[k].fixed)
		in_scenes.append(levels[k].nodes + levels[k].fixed)
	if not _angles_kept(manifest, by_name, in_scenes, resolved_scenes):
		return godot_json

	var spawned := _spawners(scene_nodes, main_path, resolved_scenes)
	for k in range(1, levels.size()):
		spawned.merge(_spawners(levels[k].nodes, levels[k].path, resolved_scenes))
	for its in resolved_scenes:
		_build().misplaced_spawners(its.nodes + [its.root], its.path, diagnostics)

	# Build godot.json nodes list with stable hashes matching GodotSource { node = id }.
	var path_to_index := {}
	for n in scene_nodes:
		path_to_index[n.path] = godot_json["nodes"].size()
		godot_json["nodes"].append(_as_shown(n, -1, {"id": n.id}))
	godot_json["components"] = _components_shown(scene_nodes)
	for i in scene_nodes.size():
		var ppath := PurrLowerCarried.up(scene_nodes[i])
		if ppath != "" and path_to_index.has(ppath):
			godot_json["nodes"][i]["parent"] = path_to_index[ppath]

	_bind_contact_bodies(godot_json["nodes"], fixed_nodes, heard_events)
	_shapes_shown(godot_json["nodes"], scene_nodes + fixed_nodes, _node_id)
	godot_json["events"] = heard_events
	if not levels.is_empty():
		godot_json["levels"] = [{"path": main_path, "nodes": godot_json["nodes"], "components": godot_json["components"]}]
		for k in range(1, levels.size()):
			var lv: Dictionary = levels[k]
			var shown := _nodes_shown(lv.nodes)
			_bind_contact_bodies(shown, lv.fixed, heard_events)
			_shapes_shown(shown, lv.nodes + lv.fixed, _level_shape_id.bind(lv.path))
			godot_json["levels"].append({"path": lv.path, "nodes": shown, "components": _components_shown(lv.nodes)})
			diagnostics.append_array(shape_problems(lv.nodes + lv.fixed, lv.path))
	diagnostics.append_array(shape_problems(scene_nodes + fixed_nodes, ""))
	_say_unmet()
	for one: Dictionary in _reached:
		if not one.get("met", false):
			_say(_reached_problem(one, "No scene of the match has a node at `%s`. Write its path from the scene's root, as the Scene dock shows it." % one.path))
	# A node kept when the scene changes that its scene file shows under another
	diagnostics.append_array(keep_problems(scene_nodes, main_path, by_name))
	diagnostics.append_array(place_problems(scene_nodes, main_path, by_name))
	for k in range(1, levels.size()):
		diagnostics.append_array(keep_problems(levels[k].nodes, levels[k].path, by_name))
		diagnostics.append_array(place_problems(levels[k].nodes, levels[k].path, by_name))
	for its in resolved_scenes:
		diagnostics.append_array(keep_problems(its.nodes, its.path, by_name, true))
	for its in resolved_scenes:
		var at_root := {"path": its.path, "class": its["class"], "flat": its.flat, "body": its.body, "animator_desc": its.get("animator_desc", {})}
		diagnostics.append_array(shape_problems([at_root] + its.nodes + its.fixed, its.path))
		diagnostics.append_array(place_problems([at_root.merged({"path": "."}, true)] + its.nodes, its.path, by_name))

	# Determine physics package requirement (from manifest or baked bodies).
	var phys_mode: String = str(manifest.get("physics", "none"))
	var with_nested := _with_nested(scene_nodes, resolved_scenes)
	for k in range(1, levels.size()):
		with_nested = with_nested + levels[k].nodes + levels[k].fixed
	if phys_mode == "none":
		phys_mode = _body_physics(with_nested, resolved_scenes, fixed_nodes)

	# The animators, for purr to bake with the names the scripts use of them and the events their clips can be (what
	# purr-cs found of both: Lowerer.Unity.Animator)
	var animated := []
	var players := []
	for n in with_nested + resolved_scenes:
		var ad: Dictionary = n.get("animator_desc", {})
		for fault: Array in ad.get("faults", []):
			var said := {"file": "res://" + str(ad.at) if ad.at != "" else "", "line": 0, "col": 0, "severity": "error", "code": fault[0][1],
				"message": fault[1], "notes": []}
			_say(said)
		if ad.get("purr_name", "") != "":
			animated.append(ad)
			var classes := [n["class"]]
			for cc in _all_chain_comps(n) + _all_chain_comps(n.get("root", {})):
				classes.append(cc["class"])
			# (as the names' facts have a class: a nested one is Outer+Inner there)
			classes = classes.map(func(c: String) -> String: return by_name[c]["class"] if by_name.has(c) else c)
			players.append({"controller": ad.purr_name, "classes": classes})
	var problem := PurrBuildAnimator.write(animated, scene_purr_path.get_base_dir(), "godot-csharp", players, idents_root.get("animator", []), idents_root.get("clipEvents", []))
	if problem != "":
		diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "", "message": problem, "notes": []})
	var looks := PurrBuildAnimator.looks_of(animated)
	if not looks.is_empty():
		godot_json["looks"] = looks

	_turns = PurrLowerOff.asked(game_text) or PurrLowerOff.any(scene_nodes + fixed_nodes) \
		or resolved_scenes.any(func(s: Dictionary) -> bool: return PurrLowerOff.any([s.root] + s.nodes + s.fixed)) \
		or levels.any(func(l: Dictionary) -> bool: return PurrLowerOff.any(l.nodes + l.fixed))
	# Emit scene.purr beside game.purr.
	var before_emit := _errors()
	var scene_purr := _emit_scene_purr(game_text, scene_nodes, fixed_nodes, joint_nodes, resolved_scenes, heard_events, phys_mode, levels, spawned)
	if _tiles.used:
		godot_json.merge({"tiles": _tiles.tiles, "tilemaps": _tiles.maps})
	godot_json["pixels"] = PurrLower.pixels(_flat_places(phys_mode, scene_nodes + fixed_nodes, resolved_scenes))
	diagnostics.append_array(_navigation.problems(true))
	_settings_unused(game_text)
	if _errors() == before_emit:
		for n: Dictionary in with_nested + resolved_scenes.map(func(its: Dictionary) -> Dictionary: return its.root):
			for cls: String in _classes_on(n):
				classes_met[cls] = true
		_write_navigation(idents_root, scene_purr_path, classes_met)
		var unwritten := PurrBuild.write_meshes(_mesh_files, scene_purr_path.get_base_dir())
		if unwritten == "":
			_write_out(scene_purr_path, scene_purr)
		else:
			diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "", "message": unwritten, "notes": []})
	_mesh_files.clear()
	return godot_json


# Marks the nodes of the match's scenes that keep the angles code sets on them (PurrLowerAngles.settle, with what purr-cs found
# the code does with each's), and says whether the C# is lowered as those need: where not, it's lowered again first
func _angles_kept(manifest: Dictionary, by_name: Dictionary, in_scenes: Array[Array], made: Array) -> bool:
	var angles: Dictionary = manifest.get("angles", {})
	if angles.is_empty():
		return true
	var nodes := []
	var add := func(n: Dictionary, scene: int, path: String, of: Dictionary) -> void:
		if not n.has("wheel"):
			nodes.append({"n": n, "scene": scene, "path": path, "classes": _classes_on(n), "links": _links_on(n), "native": of.get("body", {}).get("native_class", ""), "flat": of.get("flat", false)})
	for i in in_scenes.size():
		for n: Dictionary in in_scenes[i]:
			add.call(n, i, n.path, n)
	for i in made.size():
		add.call(made[i].root, in_scenes.size() + i, ".", made[i])
		for n: Dictionary in made[i].nodes + made[i].fixed:
			add.call(n, in_scenes.size() + i, n.path, n)
	for cls: String in angles.classes:   # one that code makes with no scene
		var native: String = angles.classes[cls]
		var chain := []
		var of := cls
		while by_name.has(of) and not chain.has(of):
			chain.append(of)
			of = str(by_name[of].get("base", ""))
		nodes.append({"n": {}, "scene": -1, "path": cls, "classes": chain, "links": {}, "native": "" if native in ["Node2D", "Node3D"] else native, "flat": native.ends_with("2D")})
	var kept := PurrLowerAngles.settle(angles.found, angles.given, nodes).keys()
	kept.sort()
	var lowered: Array = angles.kept.duplicate()
	lowered.sort()
	if kept == lowered or _compiled.is_empty() or _kept != null and kept == _kept:
		return true
	_kept = kept
	_lower_again = true
	return false


# What the game's code says of how an agent's node goes (Lowerer.Unity.Agents), with its files as the project has them
static func _velocities(idents: Variant) -> Array:
	var said: Array = idents.get("agent_velocities", []) if typeof(idents) == TYPE_DICTIONARY else []
	return said.map(func(one: Dictionary) -> Dictionary:
		return one.merged({"file": "res://" + str(one.file).replace("\\", "/").trim_prefix("/"), "line": int(one.line), "col": int(one.col)}, true))


# The NavMeshes of the match beside its scene.purr, and what the game's code asks of them (Lowerer.Navigation)
func _write_navigation(idents: Variant, scene_purr_path: String, classes_met: Dictionary) -> void:
	var asks: Array = idents.get("navigation", []) if typeof(idents) == TYPE_DICTIONARY else []
	var problem := _navigation.write(scene_purr_path.get_base_dir(), "godot-csharp", asks.map(func(ask: Dictionary) -> Dictionary:
		return {"said": ask.said, "agent": ask.agent, "at": "%s:%d" % [ask.file, ask.line], "class": ask["class"] if ask["class"] != null else ""}), classes_met)
	if problem != "":
		diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "", "message": problem, "notes": []})


# The scenes the fields of a scene's nodes hold: those code makes in `made`, the player spawners' among them, those it changes to in
# `levels`, and in `holds` which node has which
func _scenes_held(root: Node, nodes: Array, levels: Dictionary, made: Dictionary, holds: Dictionary) -> void:
	var file := root.scene_file_path if root.scene_file_path != "" else PurrLower.main_scene_path()
	for n: Dictionary in nodes:
		for of: Dictionary in [n] + n.get("components", []):
			for comp: Dictionary in of.get("chain_comps", []):
				for field: String in comp.makes:
					var key: String = comp["class"] + "." + field
					var level: String = _level_fields.get(key, "")
					holds.get_or_add(key, []).append([of.path, file, comp.makes[field]])
					for path: String in comp.makes[field]:
						if level != "":
							levels[path] = true
						if level != "only":
							made[path] = true
		var spawns: String = n.get("spawner", {}).get("path", "")
		if spawns != "":
			made[spawns] = true


# ...and those the game's Resources hold, of the ones read so far
func _resources_hold(levels: Dictionary, made: Dictionary, holds: Dictionary) -> void:
	if _resources == null:
		return
	for key: String in _resources.holds:
		var level: String = _level_fields.get(key, "")
		holds.get_or_add(key, []).append_array(_resources.holds[key])
		for held: Array in _resources.holds[key]:
			for path: String in held[2]:
				if level != "":
					levels[path] = true
				if level != "only":
					made[path] = true
	_resources.holds.clear()


# The classes each scene code makes has at its root, by the scene's path
static func _roots_of(resolved: Array) -> Dictionary:
	var roots := {}
	for s: Dictionary in resolved:
		roots[s.path] = _all_chain_comps(s.root).map(func(cc: Dictionary) -> String: return cc["class"])
	return roots


# Where purr-cs has a line of the game's: {file, line, made (the line that makes a scene)}
static func _said_at(its: Dictionary) -> Dictionary:
	var file := str(its.get("file", ""))
	return {"file": "res://" + file.replace("\\", "/").trim_prefix("/") if file != "" else "", "line": int(its.get("line", 0)) if file != "" else 0, "col": 0,
		"severity": "error", "code": "", "notes": []}


# What is wrong with the scenes code loads by a path (`loaded`: {path, of (the class it's made as), made, file, line}): one
# whose root isn't of the class
func _check_loaded(loaded: Array, resolved: Array) -> void:
	var roots := _roots_of(resolved)
	for its: Dictionary in loaded:
		if roots.has(its.path) and not its.of in roots[its.path]:
			diagnostics.append(_said_at(its).merged({"message": "Purr: the root of %s isn't a %s, which `%s` asks for. Attach the %s script to that scene's root, or load a scene whose root has it." % [
				its.path, its.of, its.made, its.of]}))


# What is wrong with the fields code makes scenes from or changes the scene to (`fields`, purr-cs's: {class, field, of (the class it
# asks of the scene's root, "" for any), set (whether code assigns it), needed (whether code makes what it has and never asks if it has
# one), level ("only" where it changes to it and makes none), made (a line that does), file, line}): one needed that no node has a scene
# in, and a scene whose root isn't of the class
func _check_made(fields: Array, holds: Dictionary, resolved: Array, outside: Callable) -> void:
	var roots := _roots_of(resolved)
	var elsewhere: Variant = null
	for its: Dictionary in fields:
		var held: Array = holds.get("%s.%s" % [its["class"], its.field], [])
		var says := _said_at(its)
		if held.all(func(h: Array) -> bool: return h[2].is_empty()) and not its.get("set", false):
			if not its.get("needed", false):
				continue
			# Code instantiates a scene no node gives it, or changes to it: the match would do nothing
			if held.is_empty() and elsewhere == null:
				elsewhere = outside.call()
			if held.is_empty() and elsewhere == "":
				continue   # (no node has the class, so its code never runs)
			diagnostics.append(says.merged({"message": "Purr: `%s` has no scene: %s. %s" % [its.made,
				"the %s field is empty on %s" % [its.field, ", ".join(held.map(func(h: Array) -> String: return "%s in %s" % [h[0], h[1]] if h[0] != "." else "the root of %s" % h[1]))] if not held.is_empty()
					else "no node of the match has a scene in a %s field" % its.field,
				elsewhere if held.is_empty() else "Drag the .tscn it %s into that field in the Inspector, and build again." % ("changes to" if its.get("level", "") == "only" else "makes")]}))
			continue
		var said := {}
		for h: Array in held:
			for path: String in h[2]:
				if str(its.get("of", "")) == "" or said.has(path) or not roots.has(path) or its.of in roots[path]:
					continue
				said[path] = true
				diagnostics.append(says.merged({"message": "Purr: %s on %s holds %s, whose root isn't a %s, which `%s` asks for. Attach the %s script to that scene's root, or drag in a scene whose root has it." % [
					its.field, h[0] if h[0] != "." else "the root of %s" % h[1], path, its.of, its.made, its.of]}))


var _named_scenes := {}   # The paths of the scenes that `GD.Load` of a path worked out as the game runs may give: true
var _listed_scenes := {}  # A class whose scenes code asks for: the paths of those with one at their root: true


# The paths of the project's scenes with one of `classes` at their root, or one that extends it; "": any simulated class
static func _found_scenes(classes: Array, by_name: Dictionary) -> Array:
	if classes.is_empty():
		return []
	var roots := {}
	for cls: String in by_name:
		if "" in classes or _chain_of(cls, by_name).any(func(of: String) -> bool: return of in classes):
			roots["res://" + str(by_name[cls].get("file", "")).replace("\\", "/").trim_prefix("/")] = true
	return _build().scenes_rooted(roots)


# A class, then the simulated classes it extends
static func _chain_of(cls: String, by_name: Dictionary) -> Array:
	var out := []
	while cls != "" and not cls in out:
		out.append(cls)
		cls = str(by_name.get(cls, {}).get("base", ""))
	return out


# A found scene that the match can't have, by what is said of it since `said`, is left out with a warning: nothing may make it
# yet. Whether it was
func _let_off(its: Dictionary, said: int, by_name: Dictionary) -> bool:
	var at_root := {"path": its.path, "class": its["class"], "flat": its.flat, "body": its.body, "animator_desc": its.get("animator_desc", {})}
	var problems: Array = diagnostics.slice(said) + keep_problems(its.nodes, its.path, by_name, true) + shape_problems([at_root] + its.nodes + its.fixed, its.path) \
		+ place_problems([at_root.merged({"path": "."}, true)] + its.nodes, its.path, by_name)
	problems = problems.filter(func(p: Dictionary) -> bool: return p.severity == "error")
	if problems.is_empty():
		return false
	diagnostics.resize(said)
	for p: Dictionary in problems:
		diagnostics.append(p.merged({"file": its.path, "line": 0, "col": 0, "severity": "warning",
			"message": "`GD.Load` and `Match.Scenes` can't give this scene to simulated code until this is mended: " + p.message}, true))
	return true


# A scene that code makes, as the match has it: its root ({root, body, position, rotation, or in 2D angle, scale}) and what's under it, each from the root
func _made_scene(path: String, by_path: Dictionary, by_name: Dictionary, shapes: Array, moves: Dictionary,
		levels: Dictionary, made: Dictionary, holds: Dictionary) -> Dictionary:
	var sdesc := {"path": path, "class": "", "scale": Vector3.ONE, "body": {}, "flat": false, "position": Vector3.ZERO, "rotation": Quaternion.IDENTITY,
		"root": {}, "nodes": [], "fixed": [], "joints": []}
	var sp := load(path) as PackedScene
	PurrBuild.EditorThread.run(func() -> void:
		var sroot := sp.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
		if sroot == null:
			return
		sroot.set_meta(PurrBuild.MADE_BY_CODE, true)
		var ident := _ident_of(sroot, by_path, by_name)
		sdesc["class"] = str(ident.get("name", "")) if not ident.is_empty() else sroot.name
		if sroot is Node2D:
			var sc := sroot.get_script() as Script
			var sim_map := {sc.resource_path: true} if sc != null and not ident.is_empty() else {}
			sdesc.merge({"flat": true, "body": PurrBuild2D.describe(sroot, sroot as Node2D, sim_map).get("body", {}), "scale": sroot.scale,
				"position": sroot.position, "angle": sroot.rotation}, true)
		elif sroot is Node3D:
			sdesc.merge({"body": _build()._body(sroot), "scale": sroot.scale, "position": sroot.position, "rotation": sroot.quaternion}, true)
		var animator := PurrBuildAnimator.describe(sroot, path)
		_walker(by_path, by_name, shapes).look(animator, _simulated(sroot, by_path, by_name))
		_read_scene(sroot, by_path, by_name, shapes, sdesc.nodes, sdesc.fixed, sdesc.joints)
		_scenes_held(sroot, sdesc.nodes, levels, made, holds)
		_check_unresolved_links(sp, sdesc.nodes)
		_from_root(sroot, sdesc)
		for s: Dictionary in sdesc.body.get("shapes", []) + sdesc.body.get("shapes_off", []):   # what the animations set of them is said of the root's
			for its: Dictionary in (sdesc.root.body.get("shapes", []) + sdesc.root.body.get("shapes_off", []) if sdesc.root.has("body") else []):
				if its.has("puts") and its.node == s.get("node", ""):
					s["puts"] = its.puts
		PurrLowerCurves.bake(animator, ".", [sdesc.root.merged({"body": sdesc.body}, true)] + sdesc.nodes + sdesc.fixed)
		sdesc["animator_desc"] = PurrBuildAnimator.apart(animator, _animators)
		_link_shapes([{"path": ".", "body": sdesc.body, "flat": sdesc.flat, "chain_comps": sdesc.root.get("chain_comps", []),
			"components": sdesc.root.get("components", [])}] + sdesc.nodes + sdesc.fixed, path)
		if sdesc.root.has("tilemap"):   # Its body is one its tiles are in
			sdesc["body"] = sdesc.root.body
		_link_rays(sroot, sdesc.nodes, sdesc.fixed, path, sdesc.root)
		_build().free_instance(sroot))
	_settle(sdesc.nodes, sdesc.fixed, sdesc.root.merged({"path": ".", "body": sdesc.body, "animator_desc": sdesc.get("animator_desc", {})}, true), moves, path)
	_navigation.settle(path, sdesc.nodes + sdesc.fixed, sdesc.root)
	return sdesc


# Gives each player spawner of a scene the number of the scene it makes, and says what is wrong with one, as a GDScript
# game's are (PurrLower._spawners); {number: whether one makes it}
func _spawners(nodes: Array, file: String, resolved: Array) -> Dictionary:
	var made := {}
	for n: Dictionary in nodes:
		if not n.has("spawner"):
			continue
		var said := {"file": file, "line": 0, "col": 0, "severity": "error", "code": PurrLowerSpawner.CODE, "message": "", "notes": []}
		if n.spawner.path == "":
			said.severity = "warning"
			said.message = PurrLowerSpawner.empty(n)
		else:
			var path: String = n.spawner.path
			for i in resolved.size():
				if resolved[i].path == path:
					said.message = PurrLowerSpawner.problem(n, str(resolved[i].root.get("class", "")), resolved[i].flat)
					if said.message == "":
						n.spawner["scene"] = i
						made[i] = true
					break
		if said.message != "":
			diagnostics.append(said)
	return made


# What spawns a scene for a player spawner: the prefab it is, where the spawner has it
static func _spawned_root(s: Dictionary) -> String:
	var put := "Transform { localPosition = position, localRotation = rotation }"
	if not (s.body as Dictionary).is_empty():
		put = "Box2D.Body { position = flatPosition, angle = flatRotation }" if s.flat else "Box3D.Body { position = position, rotation = rotation }"
	return "return Spawn(GodotScenes.%s, %s, Owner { player = owner });" % [PurrLowerScene.prefab_of(s.path), put]


var _rays_asked := false   # Whether the game's code asks a RayCast (PurrLowerRay)
# The game's text with each scene change named in the code made a level's number (SceneLoads.To), set by
# _levels_of; "" where the game changes no scene
var _level_text := ""
var _menu := false
var _level_fields := {}   # "Class.Field" of each field that holds scenes to change to: "only" those, or "too" where code makes them
var _level_values := []   # the paths of the scenes code changes to as values, each told by the prefab it is
var _src_dir := ""
const CHANGE := "GetTree().ChangeSceneToFile"
const NO_LEVEL := "There's no scene at `%s` to change to. Save the scene there, or name a scene the project has (paths start with res:// and keep the file's case)."
const DEFAULT_TICK_RATE := 60   # A match's whose settings, in code, say none (SettingsAttribute.tickRate)
# A scene change the lowered game's text names a scene in, by its path
static var LEVEL_CALLS := RegEx.create_from_string("Godot\\.Levels\\.Named\\(\"((?:[^\"\\\\]|\\\\.)*)\"\\)")


# Whether the lowered game changes the scene, or reads which the match has
static func _names_scenes(game_text: String) -> bool:
	return game_text.contains("Godot.Levels.") or game_text.contains("SceneLoads.")


# The scenes simulated C# changes to: the main scene first, then each scene a constant path
# names (`Godot.Levels.Named("res://level_2.tscn")`, from `ChangeSceneToFile` or `GD.Load<PackedScene>`), each it changes to as a
# value (`Godot.Levels.Packed(portal.NextLevel)`: `values`, their paths, those in its nodes' fields among them), and where a path
# is worked out as the game runs, every scene of the project with a simulated node whose root isn't one (as GDScript's): each
# {path, nodes, fixed, joints}, the main scene's lists empty. [] for a game that changes no scene, or after saying
# what's wrong at the C# line
func _levels_of(game_text: String, main_path: String, values: Array, by_path: Dictionary, by_name: Dictionary,
		shapes: Array) -> Array:
	_level_values = values
	if not _menu and not _names_scenes(game_text):
		return []
	var levels := [{"path": main_path, "nodes": [], "fixed": [], "joints": []}]
	var index := {main_path: 0}
	var ok := true
	var text := game_text
	var found := LEVEL_CALLS.search_all(game_text)
	found.reverse()   # rewritten from the end, so each match's place holds
	var asked := []
	var absent := {}
	for m in found:
		var path := m.get_string(1).c_unescape()
		if not index.has(path) and not ResourceLoader.exists(path):
			_level_problem(game_text, m.get_start(), NO_LEVEL % path)
			absent[path] = true
			ok = false
			continue
		asked.append([m, path])
	for path: String in values:
		if not index.has(path) and not ResourceLoader.exists(path):
			ok = false
			if not absent.has(path):
				_scene_problem(game_text, path, NO_LEVEL % path)
	if not ok:
		return []
	asked.reverse()
	var worked_out := RegEx.create_from_string("Godot\\.Levels\\.Named\\((?!\")").search(game_text) != null
	var paths: Array = asked.map(func(a: Array) -> String: return a[1]) + values
	if worked_out:
		paths.append_array(_level_scenes(by_path, by_name))
	for path in paths:
		if index.has(path):
			continue
		var packed := load(path) as PackedScene
		var lv := {"path": path, "nodes": [], "fixed": [], "joints": []}
		if packed != null:
			PurrBuild.EditorThread.run(func() -> void:
				var root := packed.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
				if root != null:
					_read_scene(root, by_path, by_name, shapes, lv.nodes, lv.fixed, lv.joints)
					_check_unresolved_links(packed, lv.nodes)
					_link_shapes(lv.nodes + lv.fixed, lv.path, true)
					_link_rays(root, lv.nodes, lv.fixed, lv.path)
					_build().free_instance(root))
		# A node's number is the main scene's path's hash there; a level's, its scene's and its path's
		for n in lv.nodes + lv.fixed:
			n.id = _node_id("%s::%s" % [path, n.path])
		index[path] = levels.size()
		levels.append(lv)
	asked.reverse()
	for a in asked:
		var m: RegExMatch = a[0]
		text = text.substr(0, m.get_start()) + "SceneLoads.To(%d)" % index[a[1]] + text.substr(m.get_end())
	_level_text = text
	return levels


# The project's scenes a path worked out as the game runs may name, as a GDScript game's are found (PurrBuild._level_scenes)
static func _level_scenes(by_path: Dictionary, by_name: Dictionary) -> Array:
	return _build().new()._level_scenes(func(root: Node) -> Dictionary: return _simulated(root, by_path, by_name))


# A problem of the scene at `path`, which code names by that: said at the line that does
func _scene_problem(game_text: String, path: String, message: String) -> void:
	var named := RegEx.create_from_string("\\b%s\\b" % PurrLowerScene.prefab_of(path)).search(game_text)
	_level_problem(game_text, named.get_start() if named != null else 0, message)


# A problem of a scene change, said at the C# line it came from
func _level_problem(game_text: String, at: int, message: String) -> void:
	var place := _place(game_text, at)
	diagnostics.append({"file": place.file, "line": place.line, "col": place.col, "severity": "error", "code": "PGC0009",
		"message": message, "notes": []})


# The C# line the lowered game's character `at` came from, by game.purr.map
func _place(game_text: String, at: int) -> Dictionary:
	var place := PurrLineMap.read(_src_dir.path_join("game.purr.map")).at(game_text.substr(0, at).count("\n") + 1)
	return place if not place.is_empty() else {"file": "", "line": 0, "col": 0}


# Where the game's `[assembly: Settings(...)]` was lowered to, null for a game without one. It is all of the game's
# settings: the project's are the match's only where there is none
static func _settings_block(game_text: String) -> RegExMatch:
	return RegEx.create_from_string("(?ms)^settings\\b.*?\\}[ \\t]*$").search(game_text)


# How many ticks a second the match has
static func _ticks_of(game_text: String) -> int:
	var block := _settings_block(game_text)
	var said := RegEx.create_from_string("\\btickRate = (\\d+);").search(block.get_string()) if block != null else null
	return PurrLower.tick_rate() if block == null else said.get_string(1).to_int() if said != null else DEFAULT_TICK_RATE


# Warns of what Project Settings has for the match in a game whose settings are in code, where it does nothing
func _settings_unused(game_text: String) -> void:
	var block := _settings_block(game_text)
	if block == null:
		return
	var place := _place(game_text, block.get_start())
	for message in settings_unused(block.get_string(), PurrAuthentication.named() != "" and PurrServerAuth.in_csharp()):
		diagnostics.append({"file": place.file, "line": place.line, "col": place.col, "severity": "warning", "code": "",
			"message": message, "notes": []})


## What to say of the project's settings that `block`, the game's own, puts out of use: the changed ones that the match
## doesn't have. `script_unused`: a class of the game's C# checks who joins, and not the script the project's name
static func settings_unused(block: String, script_unused: bool) -> PackedStringArray:
	var had := PackedStringArray()
	for one: Array in [["Max Players", _build().MAX_PLAYERS, "maxPlayers", str(PurrLower.DEFAULT_MAX_PLAYERS)], ["Timeout", _build().TIMEOUT, "timeout", str(PurrLower.DEFAULT_TIMEOUT)],
			["Late Joiners", _build().LATE_JOINERS, "lateJoiners", "Checked"], ["Late Join Limit", _build().LATE_JOIN_LIMIT, "lateJoinLimit", str(PurrLower.DEFAULT_LATE_JOIN_LIMIT)],
			["Host Migration", _build().HOST_MIGRATION, "hostMigration", "false"], ["Propagate Ownership", _build().PROPAGATE_OWNERSHIP, "propagateOwnership", "true"],
			["Max Rewind", _build().MAX_REWIND, "maxRewind", "0"], ["Prediction", _build().PREDICTION, "prediction", "Rollback"],
			["Prediction Range", _build().PREDICTION_RANGE, "predictionRange", "0"],
			["Early Inputs", _build().EARLY_INPUTS, "earlyInputs", "true"]]:
		if not ProjectSettings.has_setting(one[1]):
			continue
		var value := str(ProjectSettings.get_setting(one[1]))
		var names: Array = {"Prediction": PurrLower.PREDICTIONS, "Late Joiners": PurrLower.LATE_JOINERS}.get(one[0], [])
		if not names.is_empty():
			value = names[clampi(value.to_int(), 0, names.size() - 1)]
		var code := RegEx.create_from_string("\\b%s = ([^;]+);" % one[2]).search(block)
		var match_has := code.get_string(1).trim_prefix("Prediction.").trim_prefix("LateJoiners.") if code != null else one[3] as String
		if not _same_setting(value, one[3]) and not _same_setting(value, match_has):
			had.append("%s (%s)" % [one[0], {"true": "on", "false": "off"}.get(value, value.capitalize() if not names.is_empty() else value)])
	if script_unused:
		had.append("Authenticator (%s)" % PurrAuthentication.named())
	var said := PackedStringArray()
	if not had.is_empty():
		var one := had.size() == 1
		said.append("%s in Project Settings > Cheetah %s nothing, because the game sets its settings in code. Set %s in `[assembly: Settings(...)]`, or reset %s in Project Settings" \
			% [", ".join(had), "does" if one else "do", "it" if one else "them", "it" if one else "them"])
	if PurrLower.tick_rate() != DEFAULT_TICK_RATE and not block.contains("tickRate"):
		said.append("The match runs at %d ticks a second, and not at Godot's Physics Ticks per Second (%d), because the game sets its settings in code without a tick rate. Write `tickRate = %d` in `[assembly: Settings(...)]` for Godot's, or `tickRate = %d` to keep this one" \
			% [DEFAULT_TICK_RATE, PurrLower.tick_rate(), PurrLower.tick_rate(), DEFAULT_TICK_RATE])
	return said


# Whether two settings' values, written out, are one: a number may be written in more than one way
static func _same_setting(a: String, b: String) -> bool:
	return a == b or a.is_valid_float() and b.is_valid_float() and is_equal_approx(a.to_float(), b.to_float())


# Keep scenery in its original spawn order. Only local contact listeners need its node
# in the runner, and what code moves is shown there. Append after ordinary parts so their indices and owners stay unchanged.
static func _bind_contact_bodies(shown: Array, fixed: Array, heard: Array) -> void:
	var hears := func(names: Array) -> bool: return names.any(func(n: String) -> bool: return ("PurrNet.Cheetah.Events+" + n) in heard)
	var contacts_2d: bool = hears.call(["Touched2D", "Parted2D", "Hit2D"])
	var contacts_3d: bool = hears.call(["Touched", "Parted", "Hit"])
	for n in fixed:
		if n.has("moved") or n.get("scriptless_static", false) and (contacts_2d if n.flat else contacts_3d):
			n["contact_node"] = shown.size()
			var up := PurrLowerCarried.up(n)
			shown.append(_as_shown(n, -1 if up == "" else shown.find_custom(func(s: Dictionary) -> bool: return s.path == up), {"id": n.id, "class": ""}))


# The shapes of a scene's bodies that simulated code can reach, marked (PurrLowerShape.mark), and each path of
# `GetNode<CollisionShape3D>("Door")` that finds none said at its line
func _link_shapes(nodes: Array, file: String, once := false) -> void:
	var there := PurrLowerShape.paths(nodes)
	var wanted := {}
	for n: Dictionary in nodes:
		for holder: Dictionary in [n] + n.get("components", []):
			for comp: Dictionary in holder.get("chain_comps", []):
				for held in comp.links.values():
					for path: String in held if held is Array else [held]:
						wanted[path] = true
				for s: Array in comp.get("shapes", []):
					if not there.has(s[1]):
						diagnostics.append({"file": file, "line": 0, "col": 0, "severity": "error", "code": "PGD0121",
							"message": "%s.%s holds %s, which is no shape of the match. %s" % [comp["class"], s[0], s[1], PurrLowerShape.NEEDS], "notes": []})
				for s: Dictionary in comp.get("lost_shapes", []):
					diagnostics.append({"file": "res://" + str(s.file).replace("\\", "/").trim_prefix("/"), "line": int(s.line), "col": 0, "severity": "error",
						"code": "PGD0121", "message": PurrLowerShape.not_found(there.keys(), holder.path, "GetNode(\"%s\")" % s.path, file), "notes": []})
	PurrLowerShape.mark(nodes, wanted, file if once else "")


# Reads what a scene has for navigation, leaves out of its `nodes`, as described, the rays, the obstacles, the regions and the links
# that no code of the match names (PurrLowerRay.settle), and says each path of `GetNode<RayCast3D>("Ground")` that finds none at its
# line. `fixed`: its static bodies. `above`: what they're under, where it isn't one of them
func _link_rays(root: Node, nodes: Array, fixed: Array, file: String, above := {}) -> void:
	_navigation.read(root, file, PurrBuild._world_of)   # (first, as what's named is noted there)
	var named := {}
	for n: Dictionary in ([above.merged({"path": "."}, true)] if not above.is_empty() else []) + nodes:
		for holder: Dictionary in [n] + n.get("components", []):
			for comp: Dictionary in holder.get("chain_comps", []):
				for field: String in comp.links:
					for path: String in comp.links[field] if comp.links[field] is Array else [comp.links[field]]:
						named[path] = true
					_unmet[[comp["class"], field]] = {}
				for f: Dictionary in comp.get("lost_nodes", []):
					var said := "GetNode%s(\"%s\")" % ["OrNull" if f.get("maybe", false) else "", f.path]
					var lost := {"file": "res://" + str(f.file).replace("\\", "/").trim_prefix("/"), "line": int(f.line), "col": 0, "severity": "error", "code": "PGC0209", "notes": [],
						"message": "`%s` finds a %s in %s, and the code says %s." % [said, f["is"], file, f.type] if f.has("is")
							else "`%s` names no node in %s from %s. %s" % [said, file, "its root" if holder.path == "." else holder.path,
								"A scene that code makes has only its own nodes. Find the opened scene's with `GetTree().CurrentScene.GetNode<%s>(\"%s\")`." % [f.type, str(f.path).get_file().trim_prefix("%")] if str(f.path).begins_with("..") and holder.path == "."
								else "Write its path from there, or use `GetNodeOrNull` where a scene may have none."]}
					if f.get("maybe", false) and not f.has("is"):
						_unmet.get_or_add([comp["class"], f.name], lost)
					else:
						_say(lost)
				for r: Dictionary in comp.get("lost_rays", []):
					var type: String = r.get("type", "RayCast")
					var there := nodes.filter(func(n: Dictionary) -> bool: return type in PurrLowerRay.KINDS.get(PurrLowerRay.kind_of(n), [])).map(func(n: Dictionary) -> String: return n.path)
					var maybe: bool = r.get("maybe", false)
					var problem := {"file": "res://" + str(r.file).replace("\\", "/").trim_prefix("/"), "line": int(r.line), "col": 0, "severity": "error",
						"code": "PGC0207" if type == PurrLowerTiles.LAYER else "PGC0097" if r.has("type") else "PGD0130", "message": PurrLowerRay.not_found(there, holder.path, "GetNode%s(\"%s\")" % ["OrNull" if maybe else "", r.path], file, type), "notes": []}
					if maybe:
						_unmet.get_or_add([comp["class"], r.name], problem)
					else:
						_say(problem)
	for one: Dictionary in above.get("ray", {}).get("said", []):
		_say(one)
	PurrLowerRay.settle(nodes, named, _say, _navigation, file, fixed)
	if not _rays_asked:
		PurrLowerRay.unasked(nodes + [above])
	_tiles.take(nodes, file, above.merged({"path": "."}, true) if not above.is_empty() else {})


static func _reached_problem(one: Dictionary, message: String) -> Dictionary:
	return {"file": "res://" + str(one.file).replace("\\", "/").trim_prefix("/"), "line": int(one.line), "col": 0, "severity": "error", "code": "PGC0209", "message": message, "notes": []}


# `GetNodeOrNull` is null in a scene that has none, but it was meant to find one in some scene
func _say_unmet() -> void:
	for problem: Dictionary in _unmet.values():
		if not problem.is_empty():
			diagnostics.append(problem)


# The shapes code can reach, after the nodes the runner is given: each shows the `disabled` of its Godot.CollisionShape.
# By its path, its place there; `id_of` gives a scene's its number (GodotSource)
static func _shapes_shown(shown: Array, nodes: Array, id_of := Callable()) -> Dictionary:
	var at := {}
	for n: Dictionary in nodes:
		for s: Dictionary in (n.body as Dictionary).get("shapes", []):
			if not s.has("linked"):
				continue
			var path := PurrLowerShape.path_of(n, s)
			if at.has(path):
				continue   # another piece of it
			at[path] = shown.size()
			var its := {"path": path, "class": "Godot.CollisionShape", "parent": -1}
			if id_of.is_valid():
				its["id"] = id_of.call(path)
			shown.append(its)
	return at


func _level_shape_id(path: String, level: String) -> int:
	return _node_id("%s::%s" % [level, path])


# A level's simulated nodes as the runner finds them (godot.json's levels), as the main scene's are listed
static func _nodes_shown(nodes: Array) -> Array:
	var index := {}
	for i in nodes.size():
		index[nodes[i].path] = i
	return nodes.map(func(n: Dictionary) -> Dictionary:
		return _as_shown(n, index.get(PurrLowerCarried.up(n), -1), {"id": n.id}))


# The SimulatedComponent children of a scene's nodes, as godot.json lists them
static func _components_shown(nodes: Array) -> Array:
	var out := []
	for n: Dictionary in nodes:
		for c: Dictionary in n.components:
			out.append({"path": c.path, "class": c["class"], "owner_id": n.id})
	return out


# The names of a node's components of the game's own, its classes' and its SimulatedComponent children's
static func _classes_on(n: Dictionary) -> Array:
	return _all_chain_comps(n).map(func(cc: Dictionary) -> String: return cc["class"])


# What the fields of a node's classes are set to: {"<Class>.<Field>": the paths of the nodes} (PurrLower._links_on)
static func _links_on(n: Dictionary) -> Dictionary:
	var out := {}
	for cc: Dictionary in _all_chain_comps(n):
		for field: String in cc.links:
			out.get_or_add("%s.%s" % [cc["class"], field], []).append_array((cc.links[field] if cc.links[field] is Array else [cc.links[field]]).filter(func(p: String) -> bool: return p != ""))
	return out


# The paths of the nodes in their fields
static func _paths_held(n: Dictionary) -> Array:
	var held := [n.path] if n.has("sought") else []
	for paths: Array in _links_on(n).values():
		held.append_array(paths)
	return held


# The scale the runner places a node with: none for one that grows with the node above it, which has its node's own
static func _own_scale(n: Dictionary) -> Array:
	return [] if n.has("grows") else _scale_shown(n.scale)


# A node's scale as godot.json has it
static func _scale_shown(scale: Variant) -> Array:
	return [scale.x, scale.y] if scale is Vector2 else [scale.x, scale.y, scale.z]


static func _remove_if_exists(path: String) -> void:
	if FileAccess.file_exists(path):
		DirAccess.remove_absolute(path)


## The nodes of a scene whose script has a PackedScene field of that name left empty, as "Name (path)", or the name
## alone for a child of the scene's root
static func _nodes_without(packed: PackedScene, field: String) -> PackedStringArray:
	var out := PackedStringArray()
	var root := packed.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
	if root == null:
		return out
	var stack: Array[Node] = [root]
	while not stack.is_empty():
		var node: Node = stack.pop_back()
		if node.get_script() != null and field in node and node.get(field) == null:
			var at := str(root.get_path_to(node))
			out.append(at if at == str(node.name) else "%s (%s)" % [node.name, at])
		stack.append_array(node.get_children())
	_build().free_instance(root)
	out.sort()
	return out


static func _normalize_scene_key(raw: String) -> String:
	var k := raw.strip_edges()
	if k.begins_with("this."):
		k = k.substr(5)
	return k


# Whether a node is a `type`, as C# names it: a class of the game's, or of Godot's
static func _is_named(node: Node, type: String) -> bool:
	if ClassDB.class_exists(type):
		return node.is_class(type)
	var script := node.get_script() as Script
	while script != null:
		if str(script.get_global_name()) == type or script.resource_path.get_file().get_basename() == type:
			return true
		script = script.get_base_script()
	return false


static func _class_named(node: Node) -> String:
	var script := node.get_script() as Script
	return script.resource_path.get_file().get_basename() if script != null else node.get_class()


static func _ident_of(node: Node, by_path: Dictionary, by_name: Dictionary) -> Dictionary:
	var sc := node.get_script() as Script
	if sc == null:
		return {}
	var rpath := sc.resource_path.to_lower()
	if by_path.has(rpath):
		return by_path[rpath]
	var base := sc.resource_path.get_file().get_basename()
	if by_name.has(base):
		return by_name[base]
	return {}


# A scene field's scene by its key (the field's name, "Class.Field"): where nodes give one key two scenes, both are
# kept under "?" + key, as the line `Key.Instantiate()` makes the one scene and the build can't say which
# What a scene code makes has under its root, placed from the root's own place and turn, as code puts the root where it
# wants it; the root itself apart
static func _from_root(root: Node, sdesc: Dictionary) -> void:
	for kind in ["nodes", "fixed"]:
		for n in sdesc[kind]:
			if n.path == ".":
				sdesc["root"] = n
		sdesc[kind] = sdesc[kind].filter(func(n: Dictionary) -> bool: return n.path != "." and n.flat == sdesc.flat)
	PurrBuild.from_root(root, sdesc.nodes + sdesc.fixed + sdesc.joints)


# The SimulatedComponent children of a made scene's nodes, for the runner to bind each to its node's entity: the root's
# (part_node -1) and those of the nodes under it, by their GodotPart's number; paths from the scene's root
static func _scene_components(sdesc: Dictionary) -> Array:
	var out := []
	for c in sdesc.root.get("components", []):
		out.append({"path": c.path, "class": c["class"], "part_node": -1})
	for i in sdesc.nodes.size():
		for c in sdesc.nodes[i].get("components", []):
			out.append({"path": c.path, "class": c["class"], "part_node": i})
	return out


# What the runner needs of the simulated nodes under a made scene's root, each by its GodotPart's number
static func _parts_shown(nodes: Array) -> Array:
	var index := {}
	for i in nodes.size():
		index[nodes[i].path] = i
	return nodes.map(func(n: Dictionary) -> Dictionary:
		return _as_shown(n, index.get(PurrLowerCarried.up(n), -1)))


# A node as the runner is given it: `parent` its place among them of what it's under
static func _as_shown(n: Dictionary, parent: int, its := {}) -> Dictionary:
	var out := {"path": n.path, "class": PurrLowerObstacle.shown_as(_navigation, n), "scale": _own_scale(n), "parent": parent}
	if PurrBuildAnimator.places(n):
		out["on_bone"] = true
	if n.has("pointed"):
		out["placed"] = true
	return out.merged(its, true)


# Whether a node is a SimulatedComponent's: of all the simulated bases, the one that is a plain Node (the others are
# Node3D or Node2D: Api/Simulated*.cs)
static func _is_component(node: Node, by_path: Dictionary, by_name: Dictionary) -> bool:
	return not (node is Node3D or node is Node2D) and not _ident_of(node, by_path, by_name).is_empty()




# The path of the node whose entity has what `node` is in the match: a SimulatedComponent child's parent and an agent's, as
# those are components on that node's entity; any other node's own
static func _entity_path(root: Node, node: Node, by_path: Dictionary, by_name: Dictionary) -> String:
	if node != root and (_is_component(node, by_path, by_name) or PurrBuildNavigation.is_agent(node)):
		return str(root.get_path_to(node.get_parent()))
	return str(root.get_path_to(node))


# A simulated node's components (or a SimulatedComponent child's), its classes', with what their fields hold: the nodes
# by the path of the node whose entity each is, and what the classes require put in `reqs`
static func _read_chain(root: Node, node: Node, ident: Dictionary, by_path: Dictionary, by_name: Dictionary, shapes: Array,
		reqs: Dictionary) -> Array:
	var chain_comps := _chain_components(node, ident, by_name, shapes)
	for comp in chain_comps:
		if not comp.links.is_empty():
			comp["scene"] = root.scene_file_path
		var its_shapes := []   # The paths of the collision shapes in its fields, which _link_shapes looks up
		for fname: String in comp.links:
			var held = comp.links[fname]
			for v in held if held is Array else [held]:
				if v is CollisionShape3D or v is CollisionShape2D or v is CollisionPolygon2D:
					its_shapes.append([fname, str(root.get_path_to(v))])
			comp["shapes"] = its_shapes
			comp.links[fname] = held.map(func(v) -> String: return _entity_path(root, v, by_path, by_name) if v is Node else "") if held is Array else _entity_path(root, held, by_path, by_name)
		for r in comp.requires:
			reqs[str(r)] = true
	return chain_comps


# Says of each field of a node's that the animations set (PurrLowerCurves) which component has it, and its type there
func _typed_puts(n: Dictionary, shapes: Array) -> void:
	for put: Dictionary in n.get("puts", []).filter(func(one: Dictionary) -> bool: return one.kind == "field"):
		put["is"] = []
		for holder: Dictionary in [n] + n.components:
			for cc: Dictionary in holder.chain_comps if holder.path == put.on else []:
				if cc.typed.has(put.field) and put["is"].is_empty():
					put["is"] = [cc["class"]] + cc.typed[put.field]


# A class's field as its node has it: {the property: [its place in the component, its type, whether that's an enum]}. Of a .purr
# component's, `purrs`, a struct is a property for each of its fields (`stats__armor`)
static func _typed(property: String, place: String, shape: int, shapes: Array, purrs: bool) -> Dictionary:
	var of: Dictionary = shapes[shape] if shape >= 0 and shape < shapes.size() else {}
	if not purrs or of.get("form", "") != "struct":
		return {property: [place, str(of.get("type", "")), of.get("form", "") == "enum"]}
	var out := {}
	for f: Dictionary in of.fields:
		out.merge(_typed(property + "__" + str(f.name), place + "." + str(f.name), int(f.shape), shapes, true))
	return out


# Whether an animator of the match is a node's (PurrBuildAnimator.describe)
static func _plays(n: Dictionary) -> bool:
	return n.get("animator_desc", {}).get("purr_name", "") != ""


# Every component a described node's entity has from its classes: its own and its SimulatedComponent children's
static func _all_chain_comps(n: Dictionary) -> Array:
	var all: Array = n.get("chain_comps", []).duplicate()
	for c in n.get("components", []):
		all.append_array(c.chain_comps)
	return all


# PurrBuild's walk of a scene, which asks of a C# class the fields its simulated code has nodes in (the build's facts of it)
static func _walker(by_path: Dictionary, by_name: Dictionary, shapes: Array) -> RefCounted:
	var walk: RefCounted = _build().new()
	walk.ticks = _ticks
	walk.fields_held = func(node: Node) -> Array:
		var names := []
		var seen := {}
		var of := _ident_of(node, by_path, by_name)
		while not of.is_empty() and not seen.has(str(of.get("name", ""))):
			seen[str(of.get("name", ""))] = true
			for f in of.get("fields", []):
				if typeof(f) == TYPE_DICTIONARY and str(f.get("kind", "")) == "state":
					names.append_array(_typed(str(f.get("name", "")), "", int(f.get("shape", -1)), shapes,
						PurrSchema.node_component("res://" + str(of.get("file", ""))) != "").keys())
			var base := str(of.get("base", ""))
			of = by_name.get(base, by_name.get(base.get_slice(".", base.get_slice_count(".") - 1), {})) if base != "" else {}
		return names
	walk.nodes_found = func(root: Node) -> Array:
		var out := []
		for node: Node in [root] + root.find_children("*", "", true, false):
			var seen := {}
			var of := _ident_of(node, by_path, by_name)
			while not of.is_empty() and not seen.has(str(of.get("name", ""))):
				seen[str(of.get("name", ""))] = true
				for f: Dictionary in of.get("found", []):
					var to := node.get_node_or_null(NodePath(str(f.path)))
					if to != null and (to == root or root.is_ancestor_of(to)):
						out.append([to, "`GetNode(\"%s\")` of %s" % [f.path, of.name]])
				var base := str(of.get("base", ""))
				of = by_name.get(base, by_name.get(base.get_slice(".", base.get_slice_count(".") - 1), {})) if base != "" else {}
		for one: Dictionary in _reached if not root.has_meta(PurrBuild.MADE_BY_CODE) else []:
			var to := root.get_node_or_null(NodePath(str(one.path)))
			if to != null:
				out.append([to, "`CurrentScene.GetNode(\"%s\")`" % one.path])
		return out
	for one: Dictionary in _reached:
		walk._from_scene[str(one.path)] = true
	return walk


# What goes with what in a scene (PurrLowerCarried.settle), and then the static bodies code moves that a node is under,
# which the runner shows as that node's place is from theirs: among the others, each after what it's under
func _settle(nodes: Array, fixed: Array, root: Dictionary, moves: Dictionary, file: String) -> void:
	for message in PurrLowerCarried.settle(nodes + fixed, root, moves, _classes_on, _links_on):
		var one := {"file": file, "line": 0, "col": 0, "severity": "warning", "code": "PGD0092", "message": message, "notes": []}
		if not diagnostics.has(one):
			diagnostics.append(one)
	var over := {}
	for n: Dictionary in nodes:
		over[n.get("parent", "")] = true
	var shown := fixed.filter(func(n: Dictionary) -> bool: return n.has("moved") and over.has(n.path))
	if shown.is_empty():
		return
	for n: Dictionary in shown:
		fixed.erase(n)
	nodes.append_array(shown)
	nodes.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.order < b.order)


# A scene's nodes as the match has them, each as PurrBuild describes a GDScript game's (its walk is theirs too), with what C#
# has of its classes: {id, name, chain_comps, components: [{path, class, chain_comps}], animator (whether it has one),
# animator_desc} beside. Scenery, which nothing moves and no code is on, goes in `fixed_nodes`, joints in `joint_nodes`.
# `quiet`: it is read again later, which says what's wrong with it
func _read_scene(root: Node, by_path: Dictionary, by_name: Dictionary, shapes: Array,
		scene_nodes: Array, fixed_nodes: Array, joint_nodes: Array, quiet := false) -> void:
	var said := diagnostics.size()
	var walk := _walker(by_path, by_name, shapes)
	var found := []
	walk._walk(root, root, _simulated(root, by_path, by_name), found)
	walk.bake_curves(root, found)
	if not root.has_meta(PurrBuild.MADE_BY_CODE):
		walk._from_root(root, found)
		for one: Dictionary in _reached:
			var to := root.get_node_or_null(NodePath(str(one.path)))
			if to != null and not _is_named(to, str(one.type)) and not quiet:
				_say(_reached_problem(one, "`GetTree().CurrentScene.GetNode(\"%s\")` finds a %s in %s, and the code says %s." % [one.path, _class_named(to), root.scene_file_path, one.type]))
			one.met = one.get("met", false) or to != null
		for n: Dictionary in found:
			if n.has("from_scene"):
				n["sought"] = true
	for one: Dictionary in walk.diagnostics:
		_say(one)
	_tiles.leave_out(found)
	var file := root.scene_file_path if root.scene_file_path != "" else PurrLower.main_scene_path()
	for at in found.size():
		var n: Dictionary = found[at]
		n["order"] = at
		var node := root.get_node_or_null(NodePath(n.path))   # none for a TileMapLayer's other layers
		var ident := _ident_of(node, by_path, by_name) if node != null else {}
		if n.has("lost"):
			diagnostics.append({"file": file, "line": 0, "col": 0, "severity": "error", "code": "PGD0120",
				"message": _build().lost_script(node, n.path, str(ident.get("name", ""))), "notes": []})
			ident = {}
		if n.has("joint"):
			n["scene"] = root.scene_file_path
			joint_nodes.append(n)
			continue
		if not n.has("position"):   # Godot's own: a wheel under no car
			continue
		var reqs := {}
		n.merge({"id": _node_id(n.path), "name": n.path.get_file(), "class": str(ident.get("name", "")), "animator_desc": PurrBuildAnimator.apart(n.get("animator", {}), _animators),
			"flat": n.get("flat", false),
			"chain_comps": _read_chain(root, node, ident, by_path, by_name, shapes, reqs) if not ident.is_empty() else []}, true)
		n["components"] = n.get("components", []).map(func(c: Dictionary) -> Dictionary:
			var child := root.get_node(NodePath(c.path))
			var its := _ident_of(child, by_path, by_name)
			return {"path": c.path, "class": str(its.get("name", "")), "chain_comps": _read_chain(root, child, its, by_path, by_name, shapes, reqs)})
		n["animator"] = reqs.has("Animator.Animated") or not n.animator_desc.is_empty()
		_typed_puts(n, shapes)
		var pedals := PurrLowerVehicle.pedals_problem(n)
		if pedals == "" and node != null:
			for child in node.get_children():
				var its := child.get_script() as Script
				if its != null and its.resource_path == PurrLowerVehicle.PEDALS_SCRIPT:
					pedals = "%s is a GDScript PurrCar, which C# can't drive. Attach %s to it in place of %s, and set its fields again." % [
						root.get_path_to(child), PurrLowerVehicle.PEDALS_CSHARP_SCRIPT, PurrLowerVehicle.PEDALS_SCRIPT.get_file()]
		if pedals != "":
			diagnostics.append({"file": file, "line": 0, "col": 0, "severity": "error", "code": "PGD0128", "message": pedals, "notes": []})
		if PurrLower._still(n) and not (_tiles.used and n.has("tilemap")):
			n["scriptless_static"] = (node is StaticBody2D or node is StaticBody3D or node is CSGShape3D or node is GridMap) and node.get_script() == null
			fixed_nodes.append(n)
		else:
			scene_nodes.append(n)
	# A static body with no shape is there only where a joint is to it
	var anchors := {}
	for j in joint_nodes:
		if not j.joint.get("flat", false):
			anchors[j.joint.a] = true
			anchors[j.joint.b] = true
	for i in range(fixed_nodes.size() - 1, -1, -1):
		var fixed: Dictionary = fixed_nodes[i]
		if not fixed.flat and fixed.body.get("shapes", []).is_empty() and fixed.body.get("shapes_off", []).is_empty() and not anchors.has(fixed.path):
			fixed_nodes.remove_at(i)
	if quiet:
		diagnostics.resize(said)


# The scripts of a scene's nodes that are simulated classes, as PurrBuild takes them: {the script's path: true, or
# "component" for a SimulatedComponent's}
static func _simulated(node: Node, by_path: Dictionary, by_name: Dictionary, into := {}) -> Dictionary:
	if not _ident_of(node, by_path, by_name).is_empty():
		into[(node.get_script() as Script).resource_path] = "component" if _is_component(node, by_path, by_name) else true
	for child in node.get_children():
		_simulated(child, by_path, by_name, into)
	return into


func _emit_scene_purr(game_text: String, scene_nodes: Array, fixed_nodes: Array, joint_nodes: Array,
		resolved_scenes: Array, heard_events: Array, phys_mode: String, levels: Array = [], spawned := {}) -> String:
	_mesh_fields.clear()
	_mesh_files.clear()
	_shapes_sized = PurrLowerShape.sizes(game_text)
	_curves = PurrLowerCurves.new()
	_rigid = _rigid_asked(game_text)
	_belts = game_text.contains("Box3D.Belt>(") or game_text.contains("Box2D.Belt>(")
	_links = PurrLower.new()
	_links.reached_from_scene = _set_of(_reached.map(func(one: Dictionary) -> String: return str(one.path)))
	_keeps_beside_owner = game_text.contains("Godot.KeepBesideOwner(")
	_asks_owner = _keeps_beside_owner or ["PutOwned", "OwnerOf", "PutBesideOwner", "AboveOwner"].any(func(does: String) -> bool: return game_text.contains("Godot.%s(" % does))
	_link_types = _node_field_types(game_text)
	var settings := _settings_block(game_text)
	var has_settings := settings != null
	_sharded = has_settings and settings.get_string().contains("shards = true")
	var scene_match := RegEx.create_from_string("(?m)^scene\\s+(\\w+)").search(game_text)
	var has_scene := scene_match != null
	var scene_name := scene_match.get_string(1) if has_scene else "Main"
	var has_godot_scene := game_text.contains("component GodotScene")
	var has_godot_source := game_text.contains("component GodotSource")
	var has_godot_fixed := game_text.contains("component GodotFixed")

	var out := PackedStringArray()
	out.append("// Generated from the main scene and PackedScenes by Purr's Godot C# addon. Do not edit.")
	out.append("settings {%s }" % PurrLower.world_settings(_flat_places(phys_mode, scene_nodes + fixed_nodes, resolved_scenes)))
	if not has_settings:
		var title: String = str(ProjectSettings.get_setting("application/config/name", "Game")).replace("\\", "\\\\").replace("\"", "\\\"")
		var max_p := maxi(int(ProjectSettings.get_setting(_build().MAX_PLAYERS, PurrLower.DEFAULT_MAX_PLAYERS)), 1)
		var extra := ""
		if ProjectSettings.get_setting(_build().HOST_MIGRATION, false):
			extra += " hostMigration = true;"
		if not ProjectSettings.get_setting(_build().PROPAGATE_OWNERSHIP, true):
			extra += " propagateOwnership = false;"
		var timeout := clampi(int(ProjectSettings.get_setting(_build().TIMEOUT, PurrLower.DEFAULT_TIMEOUT)), 2, 3600)
		if timeout != PurrLower.DEFAULT_TIMEOUT:
			extra += " timeout = %d;" % timeout
		extra += PurrLower.late_join_setting(int(ProjectSettings.get_setting(_build().LATE_JOINERS, 0)),
				int(ProjectSettings.get_setting(_build().LATE_JOIN_LIMIT, PurrLower.DEFAULT_LATE_JOIN_LIMIT)))
		var rewind := float(ProjectSettings.get_setting(_build().MAX_REWIND, 0.0))
		if rewind > 0.0:
			extra += " maxRewind = %s;" % PurrLower._float(rewind)
		extra += PurrLower.prediction_setting(int(ProjectSettings.get_setting(_build().PREDICTION, 0)),
				float(ProjectSettings.get_setting(_build().PREDICTION_RANGE, 0.0)))
		if not ProjectSettings.get_setting(_build().EARLY_INPUTS, true):
			extra += " earlyInputs = false;"
		out.append("settings { title = \"%s\"; tickRate = %d; maxPlayers = %d;%s }" % [title, PurrLower.tick_rate(), max_p, extra])
	if not has_scene:
		out.append("scene Main { }")
	if not has_godot_source:
		out.append(PurrLowerScene.SOURCE)
	var any_fixed := not fixed_nodes.is_empty()
	for k in range(1, levels.size()):
		any_fixed = any_fixed or not levels[k].fixed.is_empty()
	if any_fixed and not has_godot_fixed:
		out.append("component GodotFixed { int node; }")
	if not resolved_scenes.is_empty() and not has_godot_scene:
		out.append(PurrLowerScene.SCENE)
	out.append("")

	var all_bodies := []
	for fx in fixed_nodes:
		if not (fx.body as Dictionary).is_empty():
			all_bodies.append(fx.body)
	for n in scene_nodes:
		if not (n.body as Dictionary).is_empty():
			all_bodies.append(n.body)
	for s in resolved_scenes:
		if not (s.body as Dictionary).is_empty():
			all_bodies.append(s.body)
		for under in s.nodes + s.fixed:
			if not (under.body as Dictionary).is_empty():
				all_bodies.append(under.body)
	for k in range(1, levels.size()):
		for under in levels[k].nodes + levels[k].fixed:
			if not (under.body as Dictionary).is_empty():
				all_bodies.append(under.body)

	var carried := false   # a body has a simulated node under it
	_takes = false
	if not scene_nodes.is_empty() or not levels.is_empty():
		if phys_mode == "2d":
			out.append(PurrLowerScene.pixels(_links))
			out.append("")
		var setup_params := "with %s" % scene_name
		if phys_mode == "2d":
			setup_params += ", mut Box2D.Physics physics"
		elif phys_mode == "3d":
			setup_params += ", mut Box3D.Physics physics"
		_numbered(out, scene_nodes, fixed_nodes, _node_id)
		if _menu:
			out.append(PurrLower.menu_code(levels.size()))
			setup_params += PurrLower.MENU_PARAMS
		if not _reached.is_empty():
			setup_params += ", mut %s reached" % PurrLowerNode.REACHED
		out.append("event(EarlySpawned) GodotCSharp_SetupScene(%s)" % setup_params)
		out.append("{")
		for line: String in PurrLowerNode.begin(_links):
			out.append("    " + line)
		var world := PackedStringArray()
		if phys_mode == "2d":
			var down: Vector2 = ProjectSettings.get_setting("physics/2d/default_gravity_vector", Vector2.DOWN)
			world = PurrLowerScene.world(_links, down * float(ProjectSettings.get_setting("physics/2d/default_gravity", 980.0)))
		elif phys_mode == "3d":
			world = PurrLowerScene.world(_links, PurrBuild.gravity_3d(), PurrBuild.top_spin_3d())
		for line in world:
			out.append("    " + line)
		if _menu:
			out.append(PurrLower.MENU_START)
		elif not levels.is_empty():
			out.append("    " + PurrLowerScene.stands_for(0))
		for line in PurrLowerScene.walked(_writer(), PurrLower.main_scene_path()):
			out.append("    " + line)
		carried = _emit_fill(out, scene_nodes, fixed_nodes, joint_nodes, phys_mode) or carried
		out.append("}")
		out.append("")
		# Each scene simulated code changes to, filled as the main scene is when the match loads it
		for k in range(1, levels.size()):
			var lv: Dictionary = levels[k]
			out.append(PurrLowerScene.level(k, lv.path))
			_numbered(out, lv.nodes, lv.fixed, _level_shape_id.bind(lv.path), lv.path)
			out.append(PurrLowerScene.level_fill(k, not _reached.is_empty()))
			out.append("{")
			for line: String in PurrLowerNode.begin(_links):
				out.append("    " + line)
			out.append("    " + PurrLowerScene.stands_for(k))
			for line in PurrLowerScene.walked(_writer(), lv.path):
				out.append("    " + line)
			carried = _emit_fill(out, lv.nodes, lv.fixed, lv.joints, phys_mode, lv.path) or carried
			out.append("}")
			out.append("")
		if not levels.is_empty():
			var level_paths := levels.map(func(l: Dictionary) -> String: return l.path)
			var packed := PackedStringArray()
			for path: String in _level_values:
				packed.append("        if (scene == GodotScenes.%s) return %d;\n" % [PurrLowerScene.prefab_of(path), level_paths.find(path)])
			out.append(PurrLower.levels_code(level_paths, _level_text.contains("Godot.Levels.Named("), _level_text.contains("Godot.Levels.Packed("), packed, false,
				scene_name if _level_text.contains("Godot.Levels.Join(") else "", true).strip_edges(false, true))
			out.append("")

	# The scenes code makes, a prefab each, and those it only changes to, which one with nothing in it stands for
	var only_changed := _level_values.filter(func(path: String) -> bool: return not resolved_scenes.any(func(s: Dictionary) -> bool: return s.path == path))
	if not resolved_scenes.is_empty() or not only_changed.is_empty() or game_text.contains("GodotScenes.Named(") or not _listed_scenes.is_empty():
		out.append("namespace GodotScenes")
		out.append("{")
		for path: String in only_changed:
			out.append("    prefab %s { } // %s: code changes to it" % [PurrLowerScene.prefab_of(path), path])
		for idx in resolved_scenes.size():
			var text := _prefab(idx, resolved_scenes[idx])
			out.append("    " + PurrLowerScene.numbered_scene(idx, resolved_scenes[idx].path, resolved_scenes[idx].get("shown", [])))
			for line in text:
				out.append("    " + line)
			carried = carried or resolved_scenes[idx].carried
		if game_text.contains("GodotScenes.Named("):
			out.append("    Prefab Named(string path)\n    {")
			for its: Dictionary in resolved_scenes:
				if _named_scenes.has(its.path):
					out.append("        if (path == %s) return %s;" % [JSON.stringify(its.path), PurrLowerScene.prefab_of(its.path)])
			out.append("        Debug.Log($\"Purr: GD.Load(\\\"{path}\\\") found no scene that simulated code can make: there's none there, or its root isn't of a class it instantiates one as\");")
			out.append("        return default;\n    }")
		for cls: String in _listed_scenes:
			var its: Array = resolved_scenes.map(func(s: Dictionary) -> String: return s.path).filter(func(path: String) -> bool: return _listed_scenes[cls].has(path))
			its.sort()
			out.append("    List<Prefab> Every%s()\n    {\n        return [%s];\n    }" % [cls.replace(".", "_"), ", ".join(its.map(PurrLowerScene.prefab_of))])
		out.append("}")
		out.append("")
	out.append_array(_links.link_handlers())
	var parted := "\n".join(out).contains("Godot.ScenePart {")
	if parted:
		out.append(PurrLower.parts_code(_parts_hold))
		out.append("")
	if carried:
		out.append(PurrLower.follow_body(phys_mode == "2d", _takes))
		out.append("")
	if _takes:
		out.append(PurrLowerCarried.glue(phys_mode == "2d", carried, parted))
		out.append("")

	var wheeled := func(s: Dictionary) -> bool: return s.nodes.any(func(n: Dictionary) -> bool: return n.has("wheel"))
	if wheeled.call({"nodes": scene_nodes}) or resolved_scenes.any(wheeled) or levels.any(wheeled):
		out.append(PurrLowerVehicle.SHOWN.replace("\r", "").strip_edges())
		out.append("")
	if RegEx.create_from_string("(?m)^\\s*component PurrCar\\b").search(game_text) != null:
		out.append(PurrLowerVehicle.driven(true).strip_edges())
		out.append("")
	var has_spawner := func(s: Dictionary) -> bool: return s.nodes.any(func(n: Dictionary) -> bool: return n.has("spawner"))
	if has_spawner.call({"nodes": scene_nodes}) or levels.any(has_spawner):
		out.append(PurrLowerSpawner.text(spawned.keys().map(func(i: int) -> Dictionary:
			return {"number": i, "flat": resolved_scenes[i].flat, "spawn": _spawned_root(resolved_scenes[i])})))
		out.append("")

	# Embed local event hooks so Purr delivers lifecycle & [On<T>, Local] events to PurrRunner.
	var uses_visibility := game_text.contains("Chunks.") or game_text.contains("Visibility")
	if phys_mode == "2d" and all_bodies.any(func(b: Dictionary) -> bool: return b.type == "Kinematic"):
		out.append(PurrLower.animate_2d())
	if phys_mode == "3d" and all_bodies.any(func(b: Dictionary) -> bool: return b.type == "Kinematic"):
		out.append(PurrLower.animate_3d())
		out.append("")
	out.append("[Embed] local event(PlayerJoined heard) PurrEmbed_CS_PlayerJoined() { }")
	out.append("[Embed] local event(verified PlayerJoined heard) PurrEmbed_CS_PlayerJoined_Verified() { }")
	out.append("[Embed] local event(PlayerLeft heard) PurrEmbed_CS_PlayerLeft() { }")
	out.append("[Embed] local event(verified PlayerLeft heard) PurrEmbed_CS_PlayerLeft_Verified() { }")
	if not uses_visibility:
		out.append("[Embed] local event(Spawned heard) PurrEmbed_CS_Spawned_GodotSource(with GodotSource) { }")
	out.append("[Embed] local event(Destroyed heard) PurrEmbed_CS_Destroyed_GodotSource(with GodotSource) { }")
	out.append("[Embed] local event(Shown heard) PurrEmbed_CS_Shown_GodotSource(with GodotSource) { }")
	out.append("[Embed] local event(Hidden heard) PurrEmbed_CS_Hidden_GodotSource(with GodotSource) { }")
	if not resolved_scenes.is_empty() or has_godot_scene:
		if not uses_visibility:
			out.append("[Embed] local event(Spawned heard) PurrEmbed_CS_Spawned_GodotScene(with GodotScene) { }")
		out.append("[Embed] local event(Destroyed heard) PurrEmbed_CS_Destroyed_GodotScene(with GodotScene) { }")
		out.append("[Embed] local event(Shown heard) PurrEmbed_CS_Shown_GodotScene(with GodotScene) { }")
		out.append("[Embed] local event(Hidden heard) PurrEmbed_CS_Hidden_GodotScene(with GodotScene) { }")
	const PKG_PREFIXES := ["Box3D.", "Box2D.", "Chunks.", "Animator.", "Navigation.", "BehaviorTrees.", "Godot."]
	for ev in heard_events:
		var ev_s := str(ev)
		# Game-declared events (even inside C# namespaces like MyGame.MyEvent) are delivered to the embed host
		# automatically; only built-in package events (e.g. Box3D.Contact) need an [Embed] hook.
		var is_pkg := false
		for pref in PKG_PREFIXES:
			if ev_s.begins_with(pref):
				is_pkg = true
				break
		if not is_pkg:
			continue
		var safe := ev_s.replace(".", "_")
		out.append("[Embed] local event(%s heard) PurrEmbed_CS_Heard_%s() { }" % [ev_s, safe])
		out.append("[Embed] local event(verified %s heard) PurrEmbed_CS_Verified_%s() { }" % [ev_s, safe])
	out.append_array(PurrLower.mesh_assets(_mesh_files))
	out.append(_tiles.text(_writer()))
	diagnostics.append_array(_tiles.problems)
	PurrLower.keep_mesh_fields(_mesh_fields)
	_mesh_fields = {}
	var lower := PurrLower.new()
	lower.flat = phys_mode == "2d"
	var animated := _curves.text("" if phys_mode == "none" else "Box2D" if phys_mode == "2d" else "Box3D")
	if animated != "":
		out.append(animated)
	for put: Dictionary in _curves.unset:
		_say({"file": PurrLower.main_scene_path(), "line": 0, "col": 0, "severity": "warning", "code": "PGD0092", "message": put.unset, "notes": []})
	var text := PurrLowerLayers.resolve(lower, "\n".join(out) + "\n", _layers_in_code(game_text + animated))
	for e in lower.errors:
		diagnostics.append(e.merged({"severity": "error", "notes": []}))
	return text


# What a C# game's code does of collision layers, for PurrLowerLayers.resolve: Lowerer.Godot.cs says a query's mask that may
# leave layer 1 out in a line, `// @layers masks`
static func _layers_in_code(game_text: String) -> Dictionary:
	var sets := game_text.contains("Godot.SetLayer(") or game_text.contains("Godot.SetMask(") or game_text.contains("Godot.SetMonitoring(")
	return {"kept": sets or game_text.contains("Godot.Layers") or game_text.contains("Godot.Monitoring("), "masked": game_text.contains("// @layers masks"), "tagged": sets}


# What the numbers of a scene's nodes stand for, said over its fill: the nodes the runner shows, and the shapes code can reach.
# `level`: a level's file, which their numbers are made of too (_level_shape_id)
func _numbered(out: PackedStringArray, nodes: Array, fixed: Array, id_of: Callable, level := "") -> void:
	for n: Dictionary in nodes + fixed.filter(func(f: Dictionary) -> bool: return f.has("contact_node")):
		out.append(PurrLowerScene.numbered_node(n.id, n.path, level))
	var shapes := []
	_shapes_shown(shapes, nodes + fixed, id_of)
	for s: Dictionary in shapes:
		out.append(PurrLowerScene.numbered_node(s.id, s.path, level))


# The lines that spawn a scene's nodes, in its fill (the main scene's or a level's): its static bodies, its simulated
# nodes, the nodes in their fields and its joints; whether a body has a simulated node under it
func _emit_fill(out: PackedStringArray, scene_nodes: Array, fixed_nodes: Array, joint_nodes: Array,
		phys_mode: String, level := "") -> bool:
	var lower := _writer()
	var joints := joint_nodes.filter(func(j: Dictionary) -> bool: return phys_mode == ("2d" if j.joint.get("flat", false) else "3d"))
	for line in PurrLowerScene.lines(lower, _scenery(fixed_nodes) + scene_nodes + joints, _says({
		"held": func(n: Dictionary) -> bool: return not n.has("scenery") or phys_mode == ("2d" if n.flat else "3d"),
		"node_of": func(n: Dictionary) -> String:
			return "%s { node = %d }" % ["GodotFixed" if n.has("scenery") and not n.has("contact_node") else "GodotSource", n.id],
		"shape_of": func(path: String) -> String:
			return "" if path == "" else "GodotSource { node = %d }" % (_node_id(path) if level == "" else _level_shape_id(path, level)),
		"links": _link_lines,
		"joint": func(j: Dictionary, bodies: Dictionary, world: String) -> Array:
			return _joint(j, bodies, world) if phys_mode == ("2d" if j.joint.get("flat", false) else "3d") else [],
	})):
		out.append("    " + line)
	_takes = _takes or lower.carried
	return lower._carries


# Scenery, told from the nodes the runner shows where both are spawned
static func _scenery(fixed: Array) -> Array:
	return fixed.map(func(n: Dictionary) -> Dictionary: return n.merged({"scenery": true}))


# What a C# game says of its nodes to PurrLowerScene, whichever scene they are in: their classes', and the nodes in their
# fields. What is said there of one scene's is in `more`
func _says(more: Dictionary) -> Dictionary:
	return more.merged({
		"values": _values,
		"fields": _paths_held,
	})


# The entities of a scene's joint (PurrLowerJoints), refused as a GDScript game's is
func _joint(j: Dictionary, bodies: Dictionary, world: String) -> Array:
	var lower := PurrLower.new()
	lower._file = j.get("scene", "")
	var made := PurrLowerJoints.made(lower, j, bodies, world)
	for e in lower.errors:
		diagnostics.append(e.merged({"severity": "error", "notes": []}))
	return made


var _takes := false   # a body goes with the node it's under (PurrLowerCarried)
static var _asks_owner := false   # some code adds a node to an `Owner`, or beside one (PurrLowerScene.owner)
static var _keeps_beside_owner := false   # ...beside one, in a game that changes the scene
static var _sharded := false   # the world is split between servers by place (`shards = true`)
# PurrLower, which writes a GDScript game's bodies: a mesh or a height map it writes to a file is the whole build's
static var _mesh_fields := {}
static var _mesh_files := {}
static var _navigation := PurrBuildNavigation.new()   # the NavigationRegion3Ds of the match's scenes
static var _tiles := PurrBuildTiles.new()   # ...and their TileMapLayers, where simulated code uses one
static var _rigid := {}   # _rigid_asked of the game's code


# What a rigid body has where the code asks `is RigidBody3D` or `is RigidBody2D` (Lowerer.Godot.Nodes.cs, GodotRigid),
# for PurrLower._place
static func _rigid_asked(game_text: String) -> Dictionary:
	var asked := {}
	for cls in ["RigidBody3D", "RigidBody2D"]:
		if game_text.contains("    component %s { }" % cls):
			asked[cls] = cls
	return asked


static func _writer() -> PurrLower:
	var lower := PurrLower.new()
	lower.mesh_fields = _mesh_fields
	lower.mesh_files = _mesh_files
	lower.navigation = _navigation
	lower.tiles = _tiles
	lower.shapes_sized = _shapes_sized
	lower.curves = _curves
	lower._body_tags = _rigid
	lower.belts = _belts
	lower.turns = _turns
	lower.sharded = _sharded
	lower.asks_owner = _asks_owner
	lower.keeps_beside_owner = _keeps_beside_owner
	lower.moves.gives = _gives
	lower.plain = _plain
	lower.found = _found
	lower.asks_places = _asks_places
	lower.put_beside = _put_beside
	lower.places_classes = _classes_on
	return lower


# The components a node has from its classes and its SimulatedComponent children's, and its animator
static func _values(n: Dictionary) -> Array:
	var comps := _all_chain_comps(n).map(func(cc: Dictionary) -> String: return cc["class"] if cc.fields.is_empty() else _component(cc["class"], cc.fields))
	if n.get("animator", false):
		comps.append(PurrBuildAnimator.component_expr(n.get("animator_desc", {})))
	return comps


# The nodes dragged into a node's fields and its components', sent to them once all are spawned (PurrLower.link_line):
# each class's EarlySpawned has run by then, and what it wrote stays
func _link_lines(n: Dictionary, names: Dictionary) -> PackedStringArray:
	var out := PackedStringArray()
	for cc in _all_chain_comps(n):
		if not cc.links.is_empty():
			var given := _linked_fields(cc, names, true)
			out.append(_links.link_line(names[n.path], cc["class"], given.keys().map(func(field: String): return [field, given[field]] + _link_type(cc, field))))
	out.append_array(PurrLowerNode.put(_links, n, names[n.path]))
	return out


# The type of a class's field that holds nodes, [] where the game's text says none
func _link_type(cc: Dictionary, field: String) -> Array:
	var type: String = _link_types.get(cc["class"], {}).get(field, "")
	return [] if type == "" else [type]


# The fields that hold nodes in a game's Purr: {component: {field: type}}, each class by its whole name, which the text
# leaves out where it's the component's own namespace's (`List<Entity<Gun>> Pair;` in `namespace Arena`)
static func _node_field_types(game_text: String) -> Dictionary:
	var namespace_re := RegEx.create_from_string("^namespace ([\\w.]+)$")
	var component_re := RegEx.create_from_string("^\\s*component (\\w+)$")
	var field_re := RegEx.create_from_string("^\\s*(?:\\[[^\\]]*\\]\\s*)*((?:List<)?Entity(?:<([\\w.]+)>)?>?) (\\w+)(?: = .*)?;")
	var found := {}
	var held := []   # [component, field, type, the class it names]
	var space := ""
	var component := ""
	for raw in game_text.split("\n"):
		var line := raw.trim_suffix("\r")
		if line == "}":
			space = ""
		if line.strip_edges() == "}":
			component = ""
		var m := namespace_re.search(line)
		if m != null:
			space = m.get_string(1)
			continue
		m = component_re.search(line)
		if m != null:
			component = m.get_string(1) if space == "" else space + "." + m.get_string(1)
			found[component] = {}
			continue
		m = field_re.search(line) if component != "" else null
		if m != null:
			held.append([component, m.get_string(3), m.get_string(1), m.get_string(2)])
	for field in held:
		var type: String = field[2]
		var within: PackedStringArray = field[0].split(".")
		while field[3] != "" and within.size() > 1:
			within.remove_at(within.size() - 1)
			var whole: String = ".".join(within) + "." + field[3]
			if found.has(whole):
				type = type.replace("Entity<%s>" % field[3], "Entity<%s>" % whole)
				break
		found[field[0]][field[1]] = type
	return found


# ...and the same of a node of a scene code makes, whose prefab says them: [component, [[field, value], ...]] each
func _link_fields(n: Dictionary, names: Dictionary) -> Array:
	return _all_chain_comps(n).filter(func(cc: Dictionary) -> bool: return not cc.links.is_empty()).map(func(cc: Dictionary) -> Array:
		var given := _linked_fields(cc, names, false)
		return [cc["class"], given.keys().map(func(field: String) -> Array: return [field, given[field]])])


# A component's fields that hold nodes, each by what names it there; `typed`: said to be of the field's class
func _linked_fields(cc: Dictionary, names: Dictionary, typed: bool) -> Dictionary:
	var given := {}
	for field in cc.links:
		var held = cc.links[field]
		var type: String = _link_types.get(cc.get("class", ""), {}).get(field, "").trim_prefix("List<")
		var said := "%s" if not typed or not type.begins_with("Entity<") else type.substr(0, type.find(">") + 1) + "(%s)"
		if held is Array:
			var items := PackedStringArray()
			for i in held.size():
				items.append("default" if held[i] == "" else said % _link_name(cc, field, held[i], names, i))
			given[field] = "[%s]" % ", ".join(items)
		else:
			given[field] = said % _link_name(cc, field, held, names)
	return given


# A resolved Inspector path may point at a presentation-only node. Only the entities spawned here can be linked.
func _link_name(cc: Dictionary, field: String, path: String, names: Dictionary, index := -1) -> String:
	var binding: String = names.get(path, "")
	if binding == "" and cc.get("shapes", []).any(func(s: Array) -> bool: return s[1] == path):
		return "default"   # which _link_shapes said
	if binding == "":
		var slot := field if index < 0 else "%s[%d]" % [field, index]
		diagnostics.append({"file": cc.get("scene", ""), "line": 0, "col": 0, "severity": "error", "code": "PGD0106",
			"message": "[Export] %s.%s is set to '%s', which has no place in the match. Set it to a Node3D or a Node2D, such as a Marker3D, or clear the reference." % [
				cc["class"], slot, path], "notes": []})
	return binding


static func _body_physics(nodes: Array, scenes: Array, fixed: Array) -> String:
	for group in [nodes, scenes, fixed] + scenes.map(func(scene: Dictionary) -> Array: return scene.fixed):
		for n in group:
			if not (n.body as Dictionary).is_empty():
				return "2d" if n.flat else "3d"
	# A plain identity may cast rays against only unscripted scenery, and its RayCast nodes look with none there
	for n in nodes:
		if n.has("ray"):
			return "2d" if n.flat else "3d"
	for scene in scenes:
		if scene.get("root", {}).has("ray"):
			return "2d" if scene.flat else "3d"
	return "none"


# Whether the match is in 2D (PurrLower.flat_places): its bodies are, or with none, what's in it is, and nothing in 3D
static func _flat_places(phys_mode: String, nodes: Array, scenes: Array) -> bool:
	var placed := nodes + scenes
	return phys_mode == "2d" or phys_mode == "none" and not placed.is_empty() and placed.all(func(n: Dictionary) -> bool: return n.get("flat", false))


static func _with_nested(scene_nodes: Array, resolved_scenes: Array) -> Array:
	var all := scene_nodes.duplicate()
	for s in resolved_scenes:
		all.append_array(s.nodes)
	return all


# The scene code makes as number `idx`, as the prefab it is (PurrLowerScene.tree), as PurrLower._prefab does for a GDScript game
func _prefab(idx: int, s: Dictionary) -> PackedStringArray:
	var flat: bool = s.flat
	var lower := _writer()
	var root: Dictionary = s.root.merged({"path": ".", "class": s.get("class", ""), "body": s.body, "flat": flat, "scale": s.scale, "position": s.position,
		"animator_desc": s.get("animator_desc", {})}, true)
	var parts: Array = lower._place(root, lower._float2(s.position) if flat else lower._float3(s.position), lower._float(s.angle) if flat else lower._quat(s.rotation))
	parts.append_array(_values(root))
	var animated := _curves.component(lower, root, {}, root.path) if PurrLowerCurves.by_itself(root) else ""
	if animated != "":
		parts.append(animated)
	parts.append_array(_navigation.of_made_root(s.path))
	if root.has("ray"):
		parts.append(PurrLowerRay.component(lower, root.ray, {}))
	parts.append_array(_tiles.components(lower, root))
	parts.append_array(PurrLowerScene.owner(lower, root, {}))
	parts.append("GodotScene { scene = %d }" % idx)
	if not s.body.is_empty() and not _all_chain_comps(root).any(func(cc: Dictionary) -> bool: return cc.get("of_body", false)):
		parts.append("Godot.BodyRoot")
	if _turns:   # its mode, and whether its body stays while it's off
		parts.append_array(PurrLowerOff.components(root, {"mode": root.get("off", {}).get("mode", 0), "between": 0}, true))
	var part := func(node: int) -> String: return "Godot.ScenePart { root = this.root, node = %d }" % (node + idx * PurrLower.PART_SCENE if node >= 0 else -1)
	var index := {}   # the path of each node the runner shows: its place among them
	for i in s.nodes.size():
		index[s.nodes[i].path] = i
	var out := PurrLowerScene.tree(lower, PurrLowerScene.prefab_of(s.path), s.path, _scenery(s.fixed) + s.nodes + s.joints.filter(func(j: Dictionary) -> bool: return j.joint.get("flat", false) == flat), _says({
		"held": func(_n: Dictionary) -> bool: return true,
		"node_of": func(n: Dictionary) -> String: return part.call(n.get("contact_node", -1) if n.has("scenery") else index[n.path]),
		"shape_of": func(path: String) -> String: return part.call(s.shape_parts[path] if path != "" else -1),
		"links": _link_fields,
		"joint": _joint,
	}), {"node": root, "parts": parts, "walked": _navigation.of_made(s.path) != ""})
	s["carried"] = lower._carries
	_takes = _takes or lower.carried
	_parts_hold = _parts_hold or lower.parts_hold
	return out


# What the match can't hold of these nodes' bodies, as a GDScript game's are said (PurrLower._shapes_held). `scene` is
# the one code makes they are in, "" for the main scene
## A node whose C# keeps it when the scene changes (`Reparent(GetTree().Root)`, its identity's `keeps`, or a base's), where
## its scene file shows it under another node or at its scene's root: the build says so, as GDScript's does
## (PurrLower._keeps_nested). `instanced`: the nodes are under the root of a scene code instantiates
static func keep_problems(nodes: Array, scene: String, by_name: Dictionary, instanced := false) -> Array[Dictionary]:
	var lower := PurrLower.new()
	lower.keep_call = "Reparent(GetTree().Root)"
	for n in nodes:
		var cls: String = str(n.get("class", ""))
		var ident: Dictionary = by_name.get(cls, {})
		for step in 32:   # the class, then the classes it extends, by name
			var keeps = ident.get("keeps")
			if keeps is Dictionary:
				lower.keeps[cls] = {"file": str(keeps.get("file", "")), "line": int(keeps.get("line", 0))}
				break
			ident = by_name.get(str(ident.get("base", "")), {})
			if ident.is_empty():
				break
		lower._keeps_nested(n, scene, instanced)
	for e in lower.errors:
		e.merge({"severity": "error", "notes": []})
	return lower.errors


## A physics body whose class is a plain node's (SimulatedIdentity) and has its place in simulated code (its identity's
## `place`, or a base's), as a GDScript game's is said (PurrLower._on_a_body)
static func place_problems(nodes: Array, scene: String, by_name: Dictionary) -> Array[Dictionary]:
	var lower := PurrLower.new()
	lower.static_bases = true
	for n in nodes:
		var cls: String = str(n.get("class", ""))
		var ident: Dictionary = by_name.get(cls, {})
		if ident.is_empty() or (n.body as Dictionary).is_empty():
			continue
		var chain := []
		while not ident.is_empty() and not ident.name in chain:   # the class, then the classes it extends, by name
			chain.push_front(ident.name)
			var place = ident.get("place")
			if place is Dictionary:
				lower._place_asked[ident.name] = true
				lower._place_lines[ident.name] = {"file": str(place.get("file", "")), "line": int(place.get("line", 0)), "col": 0}
			ident = by_name.get(str(ident.get("base", "")), {})
		lower.add_class(cls, {"base": "SimulatedIdentity2D" if n.flat else "SimulatedIdentity", "chain": chain, "file": ""})
		lower._on_a_body(n, scene)
	for e in lower.errors:
		e.merge({"severity": "error", "notes": []})
	return lower.errors


## ...and what the Inspector sets on a car that moves none of its wheels, a warning (PurrLower._said_for_nothing)
static func shape_problems(nodes: Array, scene: String) -> Array[Dictionary]:
	var lower := PurrLower.new()
	lower._placing = scene
	for n in nodes:
		lower._shapes_held(n, scene)
		if (n.body as Dictionary).get("vehicle", {}).values().any(func(v: float) -> bool: return v != 0.0):
			lower._said_for_nothing(n, n.body.vehicle)
	for e in lower.errors:
		e.merge({"severity": "error", "notes": []})
	for w in lower.warnings:
		w.merge({"severity": "warning", "notes": []})
	return lower.errors + lower.warnings


# A .purr struct that a component's node holds, by its fields' own properties (`stats__armor`), none of which is one of the
# component's (`own`)
static func _struct_literal(node: Node, path: String, shape: int, shapes: Array, own: Dictionary) -> String:
	var fields := PackedStringArray()
	for f: Dictionary in shapes[shape].fields:
		var at := path + "__" + str(f.name)
		var said := ""
		if int(f.shape) >= 0 and shapes[int(f.shape)].form == "struct":
			said = _struct_literal(node, at, int(f.shape), shapes, own)
		elif not own.has(at):
			said = _purr_literal(node.get(at), int(f.shape), shapes)
		if said != "":
			fields.append("%s = %s" % [f.name, said])
	return "%s { %s }" % [shapes[shape].type, ", ".join(fields)] if not fields.is_empty() else ""


static func _purr_literal(val, shape: int, shapes: Array = []) -> String:
	var of: Dictionary = shapes[shape] if shape >= 0 and shape < shapes.size() else {}
	if str(of.get("form", "")) == "data":   # a Resource of the game's, by its row
		return _resources.row(val as Resource) if _resources != null else ""
	if str(of.get("form", "")) == "prefab":   # a scene code makes, by its prefab
		return "GodotScenes." + PurrLowerScene.prefab_of(val.resource_path) if val is PackedScene and val.resource_path != "" else "default"
	if val is Dictionary:
		if str(of.get("form", "")) != "map":
			return ""
		var pairs := PackedStringArray()
		for key in val:
			var pair := [_purr_literal(key, int(of.key), shapes), _purr_literal(val[key], int(of.element), shapes)]
			if "" in pair:
				return ""
			pairs.append("%s: %s" % pair)
		return "[%s]" % ", ".join(pairs)
	if typeof(val) >= TYPE_ARRAY: # ...and each packed array
		if str(of.get("form", "")) != "list" and (val.is_empty() or int(of.get("length", -1)) != val.size()):
			return ""
		var each := PackedStringArray()
		for v in val:
			each.append(_purr_literal(v, int(of.get("element", -1)), shapes))
		return "" if each.has("") else "[%s]" % ", ".join(each)
	match typeof(val):
		TYPE_INT:
			if str(of.get("form", "")) == "enum":
				var etype := str(of.get("type", of.get("enum", "")))
				if etype != "":
					return "%s(%s)" % [etype, PurrLower._whole(val)]
			if str(of.get("type", "")) == "PlayerID":   # 0 is none in the Inspector
				return "PlayerID(%d)" % (int(val) - 1) if int(val) > 0 else "default"
			return PurrLower._whole(val)
		TYPE_FLOAT:
			return _field_double(val) if str(of.get("type", "")) == "double" else PurrLower._float(val)
		TYPE_BOOL:
			return "true" if val else "false"
		TYPE_VECTOR2:
			var v2: Vector2 = val
			return PurrLower._float2(v2)
		TYPE_VECTOR3:
			return PurrLower._float3(val as Vector3)
		TYPE_QUATERNION:
			return PurrLower._quat(val as Quaternion)
		TYPE_VECTOR2I, TYPE_VECTOR3I, TYPE_COLOR:
			return PurrLower._value(val)
		# ...and as the C# lowering has these (Lowerer.Godot.Math.cs, GodotValueTypes)
		TYPE_VECTOR4:
			return "float4(%s, %s, %s, %s)" % [PurrLower._float(val.x), PurrLower._float(val.y), PurrLower._float(val.z), PurrLower._float(val.w)]
		TYPE_RECT2:
			return "Rect(%s, %s, %s, %s)" % [PurrLower._float(val.position.x), PurrLower._float(val.position.y), PurrLower._float(val.size.x), PurrLower._float(val.size.y)]
		TYPE_BASIS:
			return "float3x3(%s, %s, %s)" % [PurrLower._float3(val.x), PurrLower._float3(val.y), PurrLower._float3(val.z)]
		TYPE_STRING:
			return "\"" + PurrLower._escape_str(str(val)) + "\"" if shape == -1 or str(of.get("form", "")) == "string" else ""
	return ""


# A `double`'s digits, with the `d` without which Purr reads a float
static func _field_double(v: float) -> String:
	return String.num_scientific(v) + "d" if is_finite(v) else PurrLower._float(v)


static var _resources: PurrBuildResources   # The rows of the game's own Resources, while it is baked
static var _gives := false   # Whether code puts a node there is under another (PurrLowerCarried.moves)
static var _parts_hold := false   # Whether a node under a made root has others go with it (PurrLower.parts_hold)
static var _turns := false   # Whether a node of the match is ever disabled, by code or as its scene is saved (PurrLowerOff)
static var _ticks := 60   # How many ticks a second the match has
static var _shapes_sized := false   # Whether the game's code moves or resizes a collision shape
static var _curves := PurrLowerCurves.new()   # ...and what its animations set of the match
static var _belts := false   # ...or reads or sets how fast what is on a body is carried (PurrLowerBelt)
var _links := PurrLower.new()   # Whose link events a build's scenes send (_link_lines)
var _link_types := {}           # What the game's components hold nodes as (_node_field_types)


# A node's number in GodotSource and GodotFixed: its path's hash, the same in every build while its path is, and the
# next free one where another path of this build has it (as GDScript's _node_id), so two nodes are never one
var _node_ids := {}     # path -> id
var _ids_taken := {}    # id -> true


func _node_id(path: String) -> int:
	if _node_ids.has(path):
		return _node_ids[path]
	var id := _hash31(path)
	while _ids_taken.has(id) or id == 0:
		id = (id + 1) & 0x7fffffff
	_ids_taken[id] = true
	_node_ids[path] = id
	return id


static func _hash31(text: String) -> int:
	var h: int = 2166136261
	for b in text.to_utf8_buffer():
		h = ((h ^ int(b)) * 16777619) & 0x7fffffff
	return h


# PurrBuild, which isn't named here: it names this class, and a cycle of names leaks both scripts at exit
static func _build() -> Script:
	return load("res://addons/purr/build/purr_build.gd")
