## Lowers a Godot 4 .NET project's C# simulated scripts to Purr via `purr-cs --host godot`,
## bakes `main.tscn` and referenced `PackedScene`s into `scene.purr` + `godot.json`, and writes
## `game.purr` and `game.purr.map` so PurrBuild and PurrRunner work end-to-end.
@tool
class_name PurrBuildCSharp
extends RefCounted

const CS_SIMULATED := "(?m):\\s*(SimulatedIdentity|SimulatedIdentity2D|SimulatedComponent|SimulatedRigidBody3D|SimulatedVehicleBody3D|SimulatedStaticBody3D|SimulatedAnimatableBody3D|SimulatedCharacterBody3D|SimulatedArea3D|SimulatedRigidBody2D|SimulatedStaticBody2D|SimulatedAnimatableBody2D|SimulatedCharacterBody2D|SimulatedArea2D)\\b|\\[(Simulate|On<|Command|View|Native|Worker)\\b"

var diagnostics: Array[Dictionary] = []
var output := ""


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
	output = ""
	if purr_cs == "":
		diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "",
			"message": missing_purr_cs(purr_path), "notes": []})
		return false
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
	# The scripts are lowered as the assembly Godot loads: a [ViewCall]'s number says its assembly, its class and its
	# name, and the part the C# build writes of the class has the same only when the two are one assembly
	var assembly := assembly_name(root)
	if assembly != "":
		args.append_array(PackedStringArray(["--assembly", assembly]))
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


func bake(out_dir: String, src_dir: String) -> bool:
	var game_purr := src_dir.path_join("game.purr")
	var scene_purr := src_dir.path_join("scene.purr")
	var manifest_path := out_dir.path_join("godot_csharp.json")
	# purr adds the built-in packages the match names; an older version of the addon listed them here
	if FileAccess.file_exists(src_dir.path_join("purr.packages")):
		DirAccess.remove_absolute(src_dir.path_join("purr.packages"))
	var manifest: Dictionary = {}
	if FileAccess.file_exists(manifest_path):
		var parsed = JSON.parse_string(FileAccess.get_file_as_string(manifest_path))
		if typeof(parsed) == TYPE_DICTIONARY:
			manifest = parsed
	var game_text := FileAccess.get_file_as_string(game_purr) if FileAccess.file_exists(game_purr) else ""
	_scene_values.clear()
	_level_text = ""
	_turns = false
	_gives = false
	_parts_hold = false
	_src_dir = src_dir
	_node_ids.clear()
	_ids_taken.clear()
	var said := _errors()
	var godot_json := _bake_scenes(manifest, game_text, scene_purr)
	if _errors() > said:
		return false
	# A project containing only native methods has no simulation scene to bake.
	if (game_text.contains("[Native]") or game_text.contains("local worker ")) and not FileAccess.file_exists(scene_purr) and not RegEx.create_from_string("(?m)^scene\\s+").search(game_text):
		if not _write_out(scene_purr, "scene Main { }\n"):
			return false
	var fitted := with_scene_values(_level_text if _level_text != "" else game_text, _scene_values)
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

	return _write_out(out_dir.path_join("godot.json"), JSON.stringify(godot_json, "  "))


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


const SCENE_MARK := " // @scene "
const SPAWN_MARK := " // @spawn "

# What the Inspector sets on the root of each scene code makes: "<scene's index> <class>" -> its fields, as Purr
var _scene_values := {}


# Capture the local pose before the runner attaches the node to its parent.
func _scene_pose(index: int, root: Node) -> void:
	if root is Node2D or root is Node3D:
		_scene_values["%d @position" % index] = root.position
		_scene_values["%d @rotation" % index] = root.rotation if root is Node2D else root.quaternion


# A C# game's text with what each scene's root has in the Inspector where code makes one. Lowerer.Godot.Nodes.cs writes
# `Bullet GodotScene1_Bullet() { return Bullet { }; } // @scene 1 Bullet`, a line this writes whole, again and again.
static func with_scene_values(text: String, values: Dictionary) -> String:
	if not text.contains(SCENE_MARK) and not text.contains(SPAWN_MARK):
		return text
	var lines := text.split("\n")
	for i in lines.size():
		if lines[i].contains(SPAWN_MARK):
			lines[i] = _as_whole(lines[i], values)
			continue
		var at := lines[i].find(SCENE_MARK)
		if at < 0:
			continue
		var of := lines[i].substr(at + SCENE_MARK.length()).strip_edges()
		var made := of.split(" ")
		if made.size() == 3:
			# A typed root pose helper. Keep its standalone default for an unresolved scene.
			var key := made[0] + " " + made[1]
			if values.has(key):
				lines[i] = "%s GodotScene%s__%s() { return %s; }%s%s" % [made[2], made[0], made[1].trim_prefix("@"),
					_purr_literal(values[key], -1), SCENE_MARK, of]
			continue
		if values.has(of):   # (a body the bake wrote nothing of keeps what purr-cs did)
			var its = values[of]
			lines[i] = "%s GodotScene%s_%s() { return %s; }%s%s" % [made[1], made[0], made[1].replace(".", "_"),
				its if its is String else _component(made[1], its), SCENE_MARK, of]
	return "\n".join(lines)


# A spawn with what the scene's root has besides: the component of a class that extends the one the line names (a Ghost made
# `as Enemy`), its shapes, layers and settings (_spawned_values), and its mode, but where the code set one. The mark goes, so
# that a line is given them once
static func _as_whole(line: String, values: Dictionary) -> String:
	var at := line.find(SPAWN_MARK)
	var made := line.substr(at + SPAWN_MARK.length()).strip_edges().split(" ")
	var chain: Array = values.get(made[0] + " @chain", [])
	var own := chain.find(made[1])
	var more := ""
	for c: String in chain.slice(own + 1) if own >= 0 else []:
		more += _component(c, values.get(made[0] + " " + c, {})) + ", "
	for key: String in ["@more", "@mode"]:
		var its: String = values.get(made[0] + " " + key, "").trim_prefix(", ")   # (_put_on)
		if its != "" and not (key == "@mode" and line.contains("Godot.ProcessMode {")):
			more += its + ", "
	var scene := "GodotScene { scene = %s }" % made[0]
	return line.substr(0, at).replace(scene, more + scene)


static func _component(name: String, fields: Dictionary) -> String:
	var parts := PackedStringArray()
	for field in fields:
		parts.append("%s = %s" % [field, fields[field]])
	return "%s { %s }" % [name, ", ".join(parts)] if not parts.is_empty() else "%s { }" % name


# ---------------------------------------------------------------------------
# Scene-tree & PackedScene baking for Godot C# SimulatedIdentity nodes

# A simulated node's components, its class's and each it derives from (the first one first): each one's name, what the
# Inspector sets of its fields as Purr (`fields`), the nodes dragged into them (`links`: a node, or an Array), the
# PackedScenes (`scenes`: their paths), and what it requires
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
		var links := {}
		var empty_slots := []
		var scenes := {}
		var purrs := PurrSchema.node_component("res://" + str(of.get("file", ""))) != ""
		var own := {}
		for f in of.get("fields", []) if purrs else []:
			own[f.name] = true
		for f in of.get("fields", []):
			if typeof(f) != TYPE_DICTIONARY:
				continue
			var name := str(f.get("name", ""))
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
			if str(f.get("kind", "")) == "unity" and val is PackedScene and val.resource_path != "":
				scenes[name] = val.resource_path
			if str(f.get("kind", "")) != "state":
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
		# ...and the rays (Lowerer.Godot.Rays.cs), and the obstacles and the regions (Lowerer.Godot.Obstacles.cs)
		var lost_rays := []
		for r: Dictionary in of.get("rays", []):
			var found := node.get_node_or_null(NodePath(str(r.path)))
			if found.is_class(r.type) if found != null and r.has("type") else found is RayCast3D or found is RayCast2D:
				links[str(r.name)] = found
			else:
				lost_rays.append(r)
		out.push_front({"class": str(of.get("name", "")), "fields": fields, "links": links, "scenes": scenes, "requires": of.get("requires", [])})
		if not empty_slots.is_empty():
			out[0]["empty_slots"] = empty_slots
		if not lost.is_empty():
			out[0]["lost_shapes"] = lost
		if not lost_rays.is_empty():
			out[0]["lost_rays"] = lost_rays
		var base := str(of.get("base", ""))
		if base == "" or seen.has(base):
			break
		seen[base] = true
		of = by_name.get(base, by_name.get(base.get_slice(".", base.get_slice_count(".") - 1), {}))
	return out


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
	var moves := PurrLowerCarried.moves(game_text)
	_gives = moves.gives
	_navigation.moves = moves
	var export_scenes := {}   # field name or "Class.Field" -> res:// path
	var scene_nodes := []     # described simulated C# nodes in main.tscn
	var fixed_nodes := []     # described static scenery bodies in main.tscn
	var joint_nodes := []     # described Joint3D nodes in main.tscn
	PurrBuild.EditorThread.run(func() -> void:
		var root := packed.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
		if root != null:
			_read_scene(root, by_path, by_name, shapes, scene_nodes, fixed_nodes, joint_nodes, export_scenes)
			_check_unresolved_links(packed, scene_nodes)
			_link_shapes(scene_nodes + fixed_nodes, main_path, true)
			_link_rays(scene_nodes, main_path)
			_navigation.read(root, main_path, PurrBuild._world_of)
			_build().free_instance(root))
	_settle(scene_nodes, fixed_nodes, {}, moves)
	_navigation.settle(main_path, scene_nodes + fixed_nodes)

	# If main.tscn has no C# simulated nodes (e.g. pure Purr ECS project), leave scene.purr absent and godot.json empty;
	# unless simulated code changes the scene, which the scenes it changes to are declared for
	if scene_nodes.is_empty() and not _names_scenes(game_text):
		_remove_if_exists(scene_purr_path)
		# A menu with nothing of the match in it, and the match's nodes in a scene only plain code opens
		if RegEx.create_from_string("\\bscene\\s+Main\\b").search(game_text) == null:
			var outside := PurrBuild.outside_match(_level_scenes(by_path, by_name), main_path, [], CHANGE)
			if outside != "":
				diagnostics.append({"file": main_path, "line": 0, "col": 0, "severity": "error", "code": "",
					"message": "Purr: the main scene has no simulated node, so there is no match to start. " + outside, "notes": []})
		_write_navigation(idents_root, scene_purr_path, classes_met)
		return godot_json

	# Resolve PackedScenes referenced by manifest["scenes"] in exact index order (GodotScene { scene = idx }).
	var manifest_scenes: Array = manifest.get("scenes", []).duplicate()
	# ...and after them those the player spawners make, each by its path in place of a field's name
	_spawner_scenes(scene_nodes, manifest_scenes, export_scenes)
	var resolved_scenes := []   # [{path, class, body, scale, fields, flat}]
	var inspected_paths := {}
	# The scenes a path worked out as the game runs may change to: any level of the project
	var level_paths := {}
	var level_scenes_read := {}
	if RegEx.create_from_string("Godot\\.Levels\\.Named\\((?!\")").search(game_text) != null:
		for path: String in _level_scenes(by_path, by_name):
			level_paths[path] = true
	# Fixed-point pass: resolving Arena.PlayerScene reveals Player.BulletScene inside player.tscn, etc.
	var progress := true
	while progress:
		progress = false
		# A level's nodes have scenes in their fields too, for a field that no node read before it has one in
		for m in LEVEL_CALLS.search_all(game_text):
			var given := m.get_string(2).c_unescape()
			level_paths[given if m.get_string(1) == "Named" else str(export_scenes.get(given, ""))] = true
		for path: String in level_paths:
			if path == "" or path == main_path or level_scenes_read.has(path) or not ResourceLoader.exists(path):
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
				var its := {}
				_collect_exports_from_node(level_root, by_path, by_name, its)
				var level_nodes := []
				_walker(by_path, by_name)._walk(level_root, level_root, _simulated(level_root, by_path, by_name), level_nodes)
				_spawner_scenes(level_nodes, manifest_scenes, export_scenes)
				_build().free_instance(level_root)
				for key: String in its:
					if not key.begins_with("?") and not export_scenes.has(key):
						export_scenes[key] = its[key]
						if its.has("?" + key):
							export_scenes["?" + key] = its["?" + key])
		for key_raw in manifest_scenes:
			var key := _normalize_scene_key(str(key_raw))
			var spath: String = export_scenes.get(key, "")
			if spath == "" or inspected_paths.has(spath) or not ResourceLoader.exists(spath):
				continue
			inspected_paths[spath] = true
			progress = true
			var sp := load(spath) as PackedScene
			if sp == null:
				continue
			PurrBuild.EditorThread.run(func() -> void:
				var sroot := sp.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
				if sroot != null:
					_collect_exports_from_node(sroot, by_path, by_name, export_scenes)
					_build().free_instance(sroot))

	for i in manifest_scenes.size():
		var key := _normalize_scene_key(str(manifest_scenes[i]))
		var spath: String = export_scenes.get(key, "")
		if export_scenes.has("?" + key):
			# Nodes give the line two scenes: the match would make the one read last for them all
			var field := key.get_slice(".", key.get_slice_count(".") - 1)
			diagnostics.append({"file": main_path, "line": 0, "col": 0, "severity": "error", "code": "",
				"message": "Purr: `%s.Instantiate()` makes one scene for every node, and the %s fields hold %s. Give the fields different names (one per scene), or the same scene in each, and build again." % [
					key, field, " and ".join(export_scenes["?" + key])],
				"notes": []})
			continue
		if spath == "":
			# Code instantiates a scene no node gives it: the match would spawn something with nothing to show
			var field := key.get_slice(".", key.get_slice_count(".") - 1)
			var empty: PackedStringArray = PurrBuild.EditorThread.run(_nodes_without.bind(packed, field))
			var outside := PurrBuild.outside_match(_level_scenes(by_path, by_name), main_path, level_scenes_read.keys(), CHANGE) if empty.is_empty() else ""
			diagnostics.append({"file": main_path, "line": 0, "col": 0, "severity": "error", "code": "",
				"message": "Purr: `%s.Instantiate()` has no scene: %s. %s" % [key,
					("the %s field is empty on %s" % [field, ", ".join(empty)]) if not empty.is_empty() else ("no node of %s, or of the scenes it makes, has a scene in a %s field" % [main_path, field]),
					outside if outside != "" else "Drag the .tscn it makes into that field in the Inspector, and build again."],
				"notes": []})
			continue
		var sdesc := {"path": spath, "class": "", "scale": Vector3.ONE, "body": {}, "flat": false,
			"root": {}, "nodes": [], "fixed": [], "joints": []}
		if spath != "" and ResourceLoader.exists(spath):
			var sp := load(spath) as PackedScene
			if sp != null:
				PurrBuild.EditorThread.run(func() -> void:
					var sroot := sp.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
					if sroot != null:
						sroot.set_meta(PurrBuild.MADE_BY_CODE, true)
						var ident := _ident_of(sroot, by_path, by_name)
						sdesc["class"] = str(ident.get("name", "")) if not ident.is_empty() else sroot.name
						if sroot is Node2D:
							sdesc["flat"] = true
							var sc := sroot.get_script() as Script
							var sim_map := {sc.resource_path: true} if sc != null and not ident.is_empty() else {}
							var d2 := PurrBuild2D.describe(sroot, sroot as Node2D, sim_map)
							sdesc["body"] = d2.get("body", {})
							sdesc["scale"] = (sroot as Node2D).scale
						elif sroot is Node3D:
							sdesc["body"] = _build()._body(sroot)
							sdesc["scale"] = (sroot as Node3D).scale
						# A root whose simulated class is a body's (its script's native base is one: SimulatedStaticBody3D, or a
						# SimulatedRigidBody3D frozen Static) is spawned with its body by the code that makes it
						# (Lowerer.Godot.Nodes.cs). A plain node's (SimulatedIdentity) is spawned with a Transform, and
						# GodotCSharp_GiveSceneBodies gives it its body
						sdesc["typed_body"] = _typed_body(sroot) if not ident.is_empty() else (sdesc.body as Dictionary).get("type", "") != "Static"
						sdesc["animator_desc"] = PurrBuildAnimator.describe(sroot, spath)
						_read_scene(sroot, by_path, by_name, shapes, sdesc.nodes, sdesc.fixed, sdesc.joints, export_scenes)
						_check_unresolved_links(sp, sdesc.nodes)
						_from_root(sroot, sdesc)
						_scene_pose(i, sroot)
						_link_shapes([{"path": ".", "body": sdesc.body, "flat": sdesc.flat, "chain_comps": sdesc.root.get("chain_comps", []),
							"components": sdesc.root.get("components", [])}] + sdesc.nodes + sdesc.fixed, spath)
						_link_rays(sdesc.nodes, spath, sdesc.root.merged({"path": "."}, true))
						_scene_values["%d @chain" % i] = sdesc.root.get("chain_comps", []).map(func(comp: Dictionary) -> String: return comp["class"])
						for comp in sdesc.root.get("chain_comps", []):
							_scene_values["%d %s" % [i, comp["class"]]] = comp.fields
						_navigation.read(sroot, spath, PurrBuild._world_of)
						_build().free_instance(sroot))
		_settle(sdesc.nodes, sdesc.fixed, sdesc.root.merged({"path": ".", "body": sdesc.body, "animator_desc": sdesc.get("animator_desc", {})}, true), moves)
		_navigation.settle(spath, sdesc.nodes + sdesc.fixed, sdesc.root)
		var parts := _parts_shown(sdesc.nodes)
		_bind_contact_bodies(parts, sdesc.fixed, heard_events)
		sdesc["shape_parts"] = _shapes_shown(parts, [{"path": ".", "body": sdesc.body}] + sdesc.nodes + sdesc.fixed)
		resolved_scenes.append(sdesc)
		godot_json["scenes"].append({
			"path": sdesc.path,
			"class": sdesc["class"],
			"scale": _scale_shown(sdesc.scale),
			"parts": parts,
			"components": _scene_components(sdesc),
		})

	# The scenes simulated code changes to (SceneLoads): the main scene first
	var levels := _levels_of(game_text, main_path, export_scenes, by_path, by_name, shapes)
	if levels.is_empty() and _names_scenes(game_text):
		return godot_json   # what's wrong is said
	for k in range(1, levels.size()):
		_settle(levels[k].nodes, levels[k].fixed, {}, moves)
		_navigation.settle(levels[k].path, levels[k].nodes + levels[k].fixed)

	var spawned := _spawners(scene_nodes, main_path, manifest_scenes, resolved_scenes)
	for k in range(1, levels.size()):
		spawned.merge(_spawners(levels[k].nodes, levels[k].path, manifest_scenes, resolved_scenes))
	for made in resolved_scenes:
		_build().misplaced_spawners(made.nodes + [made.root], made.path, diagnostics)

	# Build godot.json nodes list with stable hashes matching GodotSource { node = id }.
	var path_to_index := {}
	for n in scene_nodes:
		path_to_index[n.path] = godot_json["nodes"].size()
		godot_json["nodes"].append(_as_shown(n, -1, {"id": n.id}))
		for c in n.components:
			godot_json["components"].append({"path": c.path, "class": c["class"], "owner_id": n.id})
	for i in scene_nodes.size():
		var ppath := PurrLowerCarried.up(scene_nodes[i])
		if ppath != "" and path_to_index.has(ppath):
			godot_json["nodes"][i]["parent"] = path_to_index[ppath]

	_bind_contact_bodies(godot_json["nodes"], fixed_nodes, heard_events)
	_shapes_shown(godot_json["nodes"], scene_nodes + fixed_nodes, _node_id)
	godot_json["events"] = heard_events
	if not levels.is_empty():
		godot_json["levels"] = [{"path": main_path, "nodes": godot_json["nodes"], "components": []}]
		for k in range(1, levels.size()):
			var lv: Dictionary = levels[k]
			var shown := _nodes_shown(lv.nodes)
			_bind_contact_bodies(shown, lv.fixed, heard_events)
			_shapes_shown(shown, lv.nodes + lv.fixed, _level_shape_id.bind(lv.path))
			godot_json["levels"].append({"path": lv.path, "nodes": shown, "components": []})
			diagnostics.append_array(shape_problems(lv.nodes + lv.fixed, lv.path))
	diagnostics.append_array(shape_problems(scene_nodes + fixed_nodes, ""))
	# A node kept when the scene changes that its scene file shows under another
	diagnostics.append_array(keep_problems(scene_nodes, main_path, by_name))
	diagnostics.append_array(place_problems(scene_nodes, main_path, by_name))
	for k in range(1, levels.size()):
		diagnostics.append_array(keep_problems(levels[k].nodes, levels[k].path, by_name))
		diagnostics.append_array(place_problems(levels[k].nodes, levels[k].path, by_name))
	for made in resolved_scenes:
		diagnostics.append_array(keep_problems(made.nodes, made.path, by_name, true))
	for made in resolved_scenes:
		var at_root := {"path": made.path, "class": made["class"], "flat": made.flat, "body": made.body, "animator_desc": made.get("animator_desc", {})}
		diagnostics.append_array(shape_problems([at_root] + made.nodes + made.fixed, made.path))
		diagnostics.append_array(place_problems([at_root.merged({"path": "."}, true)] + made.nodes, made.path, by_name))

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

	_turns = PurrLowerOff.asked(game_text) or PurrLowerOff.any(scene_nodes + fixed_nodes) \
		or resolved_scenes.any(func(s: Dictionary) -> bool: return PurrLowerOff.any([s.root] + s.nodes + s.fixed)) \
		or levels.any(func(l: Dictionary) -> bool: return PurrLowerOff.any(l.nodes + l.fixed))
	# Emit scene.purr beside game.purr.
	var before_emit := _errors()
	var scene_purr := _emit_scene_purr(game_text, scene_nodes, fixed_nodes, joint_nodes, resolved_scenes, heard_events, phys_mode, levels, spawned)
	godot_json["pixels"] = PurrLower.pixels(_flat_places(phys_mode, scene_nodes + fixed_nodes, resolved_scenes))
	diagnostics.append_array(_navigation.problems(true))
	_settings_unused(game_text)
	if _errors() == before_emit:
		for n: Dictionary in with_nested + resolved_scenes.map(func(made: Dictionary) -> Dictionary: return made.root):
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


# The scenes the player spawners among a scene's nodes make, added to those the game's code does (`scenes`), each by its
# own path, which `export_scenes` then has as it has a field's
static func _spawner_scenes(nodes: Array, scenes: Array, export_scenes: Dictionary) -> void:
	for n: Dictionary in nodes:
		var path: String = n.get("spawner", {}).get("path", "")
		if path != "" and not scenes.has(path):
			scenes.append(path)
			export_scenes[path] = path


# Gives each player spawner of a scene the number of the scene it makes, and says what is wrong with one, as a GDScript
# game's are (PurrLower._spawners); {number: whether one makes it}
func _spawners(nodes: Array, file: String, scenes: Array, resolved: Array) -> Dictionary:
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
				if resolved[i].path == path and str(scenes[i]) == path:
					said.message = PurrLowerSpawner.problem(n, str(resolved[i].root.get("class", "")), resolved[i].flat)
					if said.message == "":
						n.spawner["scene"] = i
						made[i] = true
					break
		if said.message != "":
			diagnostics.append(said)
	return made


# What spawns a scene for a player spawner: its root as the code that makes one spawns it (Lowerer.Godot.Nodes.cs,
# GodotMake); the rest of it follows by its GodotScene, as theirs does
static func _spawned_root(i: int, s: Dictionary, turns := false) -> String:
	var parts := _values({"chain_comps": s.root.get("chain_comps", []), "animator": s.root.get("animator", false), "animator_desc": s.root.get("animator_desc", {})})
	var type: String = s.body.get("type", "")
	if type != "" and s.typed_body:
		parts.append_array(_body_components(s.merged({"place": "flatPosition", "turn": "flatRotation"}) if s.flat else s))
	else:
		parts.append("Transform { localPosition = position, localRotation = rotation }")
	if turns:
		parts.append_array(_modes_of(s))
	parts.append("GodotScene { scene = %d }" % i)
	parts.append("Owner { player = owner }")
	return "return Spawn(%s);" % ", ".join(parts)


# The game's text with each scene change named in the code made a level's number (SceneLoads.To), set by
# _levels_of; "" where the game changes no scene
var _level_text := ""
var _src_dir := ""
const CHANGE := "GetTree().ChangeSceneToFile"
const DEFAULT_TICK_RATE := 60   # A match's whose settings, in code, say none (SettingsAttribute.tickRate)
# A scene change the lowered game's text names a scene in: a path, or a PackedScene field
static var LEVEL_CALLS := RegEx.create_from_string("Godot\\.Levels\\.(Named|FieldScene)\\(\"((?:[^\"\\\\]|\\\\.)*)\"\\)")


# Whether the lowered game changes the scene, or reads which the match has
static func _names_scenes(game_text: String) -> bool:
	return game_text.contains("Godot.Levels.") or game_text.contains("SceneLoads.")


# The scenes simulated C# changes to: the main scene first, then each scene a constant path
# names (`Godot.Levels.Named("res://level_2.tscn")`, from `ChangeSceneToFile` or `GD.Load<PackedScene>`), each a PackedScene
# field names (`Godot.Levels.FieldScene("NextLevel")`, its scene the Inspector's), and where a path is worked out as the
# game runs, every scene of the project with a simulated node whose root isn't one (as GDScript's): each
# {path, nodes, fixed, joints}, the main scene's lists empty. [] for a game that changes no scene, or after saying
# what's wrong at the C# line
func _levels_of(game_text: String, main_path: String, export_scenes: Dictionary, by_path: Dictionary, by_name: Dictionary,
		shapes: Array) -> Array:
	if not _names_scenes(game_text):
		return []
	var levels := [{"path": main_path, "nodes": [], "fixed": [], "joints": []}]
	var index := {main_path: 0}
	var ok := true
	var text := game_text
	var found := LEVEL_CALLS.search_all(game_text)
	found.reverse()   # rewritten from the end, so each match's place holds
	var asked := []
	for m in found:
		var given := m.get_string(2).c_unescape()
		var path := given
		if m.get_string(1) == "FieldScene":
			path = str(export_scenes.get(given, ""))
			if path == "":
				_level_problem(game_text, m.get_start(), "`%s` has no scene to change to: set the PackedScene in the Inspector." % given)
				ok = false
				continue
		elif not index.has(path) and not ResourceLoader.exists(path):
			_level_problem(game_text, m.get_start(), "There's no scene at `%s` to change to. Save the scene there, or name a scene the project has (paths start with res:// and keep the file's case)." % path)
			ok = false
			continue
		asked.append([m, path])
	if not ok:
		return []
	asked.reverse()
	var worked_out := RegEx.create_from_string("Godot\\.Levels\\.Named\\((?!\")").search(game_text) != null
	var paths: Array = asked.map(func(a: Array) -> String: return a[1])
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
					_read_scene(root, by_path, by_name, shapes, lv.nodes, lv.fixed, lv.joints, {})
					_check_unresolved_links(packed, lv.nodes)
					_link_shapes(lv.nodes + lv.fixed, lv.path, true)
					_link_rays(lv.nodes, lv.path)
					_navigation.read(root, path, PurrBuild._world_of)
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


# Leaves out of `nodes`, a scene's, the rays, the obstacles and the regions that no code of the match names (PurrLowerRay.settle),
# and says each path of `GetNode<RayCast3D>("Ground")` that finds none at its line. `root`: what they're under, where it isn't
# one of them
func _link_rays(nodes: Array, file: String, root := {}) -> void:
	var named := {}
	for n: Dictionary in ([root] if not root.is_empty() else []) + nodes:
		for holder: Dictionary in [n] + n.get("components", []):
			for comp: Dictionary in holder.get("chain_comps", []):
				for held in comp.links.values():
					for path: String in held if held is Array else [held]:
						named[path] = true
				for r: Dictionary in comp.get("lost_rays", []):
					var type: String = r.get("type", "RayCast")
					var there := nodes.filter(func(n: Dictionary) -> bool: return type in PurrLowerRay.KINDS.get(PurrLowerRay.kind_of(n), [])).map(func(n: Dictionary) -> String: return n.path)
					diagnostics.append({"file": "res://" + str(r.file).replace("\\", "/").trim_prefix("/"), "line": int(r.line), "col": 0, "severity": "error",
						"code": "PGC0097" if r.has("type") else "PGD0130", "message": PurrLowerRay.not_found(there, holder.path, "GetNode(\"%s\")" % r.path, file, type), "notes": []})
	PurrLowerRay.settle(nodes, named, _say, _navigation, file)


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


# The names of a node's components of the game's own, its classes' and its SimulatedComponent children's
static func _classes_on(n: Dictionary) -> Array:
	return _all_chain_comps(n).map(func(cc: Dictionary) -> String: return cc["class"])


# What the fields of a node's classes are set to: {"<Class>.<Field>": the paths of the nodes} (PurrLower._links_on)
static func _links_on(n: Dictionary) -> Dictionary:
	var out := {}
	for cc: Dictionary in _all_chain_comps(n):
		for field: String in cc.links:
			out["%s.%s" % [cc["class"], field]] = cc.links[field] if cc.links[field] is Array else [cc.links[field]]
	return out


# The paths of the nodes in their fields
static func _paths_held(n: Dictionary) -> Array:
	var held := []
	for cc in _all_chain_comps(n):
		for paths in cc.links.values():
			held.append_array((paths if paths is Array else [paths]).filter(func(p: String) -> bool: return p != ""))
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
static func _put_scene(export_scenes: Dictionary, key: String, spath: String) -> void:
	var had: String = export_scenes.get(key, "")
	if had != "" and had != spath:
		var both: Array = export_scenes.get("?" + key, [had])
		if not both.has(spath):
			both.append(spath)
		export_scenes["?" + key] = both
	export_scenes[key] = spath


static func _collect_exports_from_node(node: Node, by_path: Dictionary, by_name: Dictionary, export_scenes: Dictionary) -> void:
	var ident := _ident_of(node, by_path, by_name)
	if not ident.is_empty():
		var cname: String = str(ident.get("name", ""))
		for f in ident.get("fields", []):
			if typeof(f) != TYPE_DICTIONARY or str(f.get("kind", "")) != "unity":
				continue
			var fname: String = str(f.get("name", ""))
			if fname == "":
				continue
			var val = node.get(fname)
			if val is PackedScene and (val as PackedScene).resource_path != "":
				var spath: String = (val as PackedScene).resource_path
				_put_scene(export_scenes, fname, spath)
				_put_scene(export_scenes, cname + "." + fname, spath)
	for child in node.get_children():
		_collect_exports_from_node(child, by_path, by_name, export_scenes)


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


# Whether a node's script is a body's own (SimulatedRigidBody3D and the like), so code that makes it gives it its body
static func _typed_body(node: Node) -> bool:
	var script := node.get_script() as Script
	if script == null:
		return false
	var base := script.get_instance_base_type()
	return ClassDB.is_parent_class(base, &"CollisionObject3D") or ClassDB.is_parent_class(base, &"CollisionObject2D")


# The path of the node whose entity has what `node` is in the match: a SimulatedComponent child's parent and an agent's, as
# those are components on that node's entity; any other node's own
static func _entity_path(root: Node, node: Node, by_path: Dictionary, by_name: Dictionary) -> String:
	if node != root and (_is_component(node, by_path, by_name) or PurrBuildNavigation.is_agent(node)):
		return str(root.get_path_to(node.get_parent()))
	return str(root.get_path_to(node))


# A simulated node's components (or a SimulatedComponent child's), its classes', with what their fields hold: the
# PackedScenes in them put by name in `export_scenes`, the nodes by the path of the node whose entity each is, and
# what the classes require put in `reqs`
static func _read_chain(root: Node, node: Node, ident: Dictionary, by_path: Dictionary, by_name: Dictionary, shapes: Array,
		export_scenes: Dictionary, reqs: Dictionary) -> Array:
	var cname: String = str(ident.get("name", ""))
	var chain_comps := _chain_components(node, ident, by_name, shapes)
	for comp in chain_comps:
		for fname: String in comp.scenes:
			_put_scene(export_scenes, fname, comp.scenes[fname])
			_put_scene(export_scenes, comp["class"] + "." + fname, comp.scenes[fname])
			_put_scene(export_scenes, cname + "." + fname, comp.scenes[fname])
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
static func _walker(by_path: Dictionary, by_name: Dictionary) -> RefCounted:
	var walk: RefCounted = _build().new()
	walk.fields_held = func(node: Node) -> Array:
		var names := []
		var seen := {}
		var of := _ident_of(node, by_path, by_name)
		while not of.is_empty() and not seen.has(str(of.get("name", ""))):
			seen[str(of.get("name", ""))] = true
			for f in of.get("fields", []):
				if typeof(f) == TYPE_DICTIONARY and str(f.get("kind", "")) == "state":
					names.append(str(f.get("name", "")))
			var base := str(of.get("base", ""))
			of = by_name.get(base, by_name.get(base.get_slice(".", base.get_slice_count(".") - 1), {})) if base != "" else {}
		return names
	return walk


# What goes with what in a scene (PurrLowerCarried.settle), and then the static bodies code moves that a node is under,
# which the runner shows as that node's place is from theirs: among the others, each after what it's under
static func _settle(nodes: Array, fixed: Array, root: Dictionary, moves: Dictionary) -> void:
	PurrLowerCarried.settle(nodes + fixed, root, moves, _classes_on, _paths_held)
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
# animator_desc} beside. Scenery, which nothing moves and no code is on, goes in `fixed_nodes`, joints in `joint_nodes`
func _read_scene(root: Node, by_path: Dictionary, by_name: Dictionary, shapes: Array,
		scene_nodes: Array, fixed_nodes: Array, joint_nodes: Array, export_scenes: Dictionary) -> void:
	var walk := _walker(by_path, by_name)
	var found := []
	walk._walk(root, root, _simulated(root, by_path, by_name), found)
	for one: Dictionary in walk.diagnostics:
		_say(one)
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
		n.merge({"id": _node_id(n.path), "name": n.path.get_file(), "class": str(ident.get("name", "")), "animator_desc": n.get("animator", {}),
			"flat": n.get("flat", false),
			"chain_comps": _read_chain(root, node, ident, by_path, by_name, shapes, export_scenes, reqs) if not ident.is_empty() else []}, true)
		n["components"] = n.get("components", []).map(func(c: Dictionary) -> Dictionary:
			var child := root.get_node(NodePath(c.path))
			var its := _ident_of(child, by_path, by_name)
			return {"path": c.path, "class": str(its.get("name", "")), "chain_comps": _read_chain(root, child, its, by_path, by_name, shapes, export_scenes, reqs)})
		n["animator"] = reqs.has("Animator.Animated") or not n.animator_desc.is_empty()
		var pedals := PurrLowerVehicle.pedals_problem(n)
		if pedals == "" and node != null:
			for child in node.get_children():
				var its := child.get_script() as Script
				if its != null and its.resource_path == PurrLowerVehicle.PEDALS_SCRIPT:
					pedals = "%s is a GDScript PurrCar, which C# can't drive. Attach %s to it in place of %s, and set its fields again." % [
						root.get_path_to(child), PurrLowerVehicle.PEDALS_CSHARP_SCRIPT, PurrLowerVehicle.PEDALS_SCRIPT.get_file()]
		if pedals != "":
			diagnostics.append({"file": file, "line": 0, "col": 0, "severity": "error", "code": "PGD0128", "message": pedals, "notes": []})
		if PurrLower._still(n):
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
	_under = game_text.contains("component GodotUnder")
	_puts_under = false
	_shapes_sized = PurrLowerShape.sizes(game_text)
	_links = PurrLower.new()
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
		extra += PurrLower.prediction_setting(int(ProjectSettings.get_setting(_build().PREDICTION, 0)))
		if not ProjectSettings.get_setting(_build().EARLY_INPUTS, true):
			extra += " earlyInputs = false;"
		out.append("settings { title = \"%s\"; tickRate = %d; maxPlayers = %d;%s }" % [title, PurrLower.tick_rate(), max_p, extra])
	if not has_scene:
		out.append("scene Main { }")
	if not has_godot_source:
		out.append("component GodotSource { int node; }")
	var any_fixed := not fixed_nodes.is_empty()
	for k in range(1, levels.size()):
		any_fixed = any_fixed or not levels[k].fixed.is_empty()
	if any_fixed and not has_godot_fixed:
		out.append("component GodotFixed { int node; }")
	if not resolved_scenes.is_empty() and not has_godot_scene:
		out.append("component GodotScene { int scene; }")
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
		out.append("event(EarlySpawned) GodotCSharp_SetupScene(%s)" % setup_params)
		out.append("{")
		var world := PackedStringArray()
		if phys_mode == "2d":
			var down: Vector2 = ProjectSettings.get_setting("physics/2d/default_gravity_vector", Vector2.DOWN)
			world = PurrLowerScene.world(_links, down * float(ProjectSettings.get_setting("physics/2d/default_gravity", 980.0)))
		elif phys_mode == "3d":
			world = PurrLowerScene.world(_links, PurrBuild.gravity_3d())
		for line in world:
			out.append("    " + line)
		if not levels.is_empty():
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
			out.append("{")
			out.append("    " + PurrLowerScene.stands_for(k))
			for line in PurrLowerScene.walked(_writer(), lv.path):
				out.append("    " + line)
			carried = _emit_fill(out, lv.nodes, lv.fixed, lv.joints, phys_mode, lv.path) or carried
			out.append("}")
			out.append("")
		var level_paths := levels.map(func(l: Dictionary) -> String: return l.path)
		if not levels.is_empty():
			out.append(PurrLower.levels_code(level_paths, _level_text.contains("Godot.Levels.Named("), false, PackedStringArray(), false).strip_edges(false, true))
			out.append("")

	# The bodies of the scenes code makes: a root of a body's class is spawned with its own (_spawned_values), and here the
	# shapes it has beside them are
	for flat in [false, true]:
		var made := []
		for idx in resolved_scenes.size():
			if resolved_scenes[idx].flat == flat and not (resolved_scenes[idx].body as Dictionary).is_empty():
				made.append({"index": idx, "scene": resolved_scenes[idx]})
		var dim := "2D" if flat else "3D"
		if made.is_empty() or phys_mode != dim.to_lower():
			continue
		var beside := PackedStringArray()
		for entry in made:
			if not _made_with_body(entry.scene):
				continue
			_spawned_values(entry.index, entry.scene)
			var parts := _parts_beside(entry.scene)
			if parts.is_empty():
				continue
			beside.append("    if (gs.scene == %d)" % entry.index)
			beside.append("    {")
			for part in parts:
				beside.append("        Spawn(%s);" % (part % "this"))
			beside.append("    }")
		if not beside.is_empty():
			out.append("event(EarlySpawned) GodotCSharp_AttachSceneBodies%s(GodotScene gs, with Box%s.Body)" % [dim, dim])
			out.append("{")
			out.append_array(beside)
			out.append("}")
			out.append("")
		out.append_array(_give_bodies(made, dim))

	if _turns:
		for i in resolved_scenes.size():
			var its := _modes_of(resolved_scenes[i])
			_scene_values["%d @mode" % i] = its[0]
			_put_on(i, its.slice(1))

	# The nodes under the root of a scene code makes
	var nested := false
	for idx in resolved_scenes.size():
		var lines := _spawn_parts(idx, resolved_scenes[idx])
		if lines.is_empty():
			continue
		out.append_array(lines)
		nested = true
		carried = carried or resolved_scenes[idx].carried
	out.append_array(_links.link_handlers())
	if nested:
		out.append(PurrLower.parts_code(_parts_hold))
		out.append("")
	if _puts_under:
		out.append(PurrLowerScene.put_under(phys_mode == "2d"))
		out.append("")
	if carried:
		out.append(PurrLower.follow_body(phys_mode == "2d", _takes))
		out.append("")
	if _takes:
		out.append(PurrLowerCarried.glue(phys_mode == "2d", carried))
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
			return {"number": i, "flat": resolved_scenes[i].flat, "spawn": _spawned_root(i, resolved_scenes[i], _turns)})))
		out.append("")

	# Embed local event hooks so Purr delivers lifecycle & [On<T>, Local] events to PurrRunner.
	var baked_animators := _with_nested(scene_nodes, resolved_scenes).any(func(n: Dictionary) -> bool: return _plays(n))
	var anim_scenes := []
	for idx in resolved_scenes.size():
		if _plays(resolved_scenes[idx]):
			anim_scenes.append({"index": idx, "desc": resolved_scenes[idx].animator_desc})
	baked_animators = baked_animators or not anim_scenes.is_empty()
	# The root of a scene code makes is spawned with what its classes are alone: its animator is given to it here
	if not anim_scenes.is_empty():
		out.append("event(EarlySpawned) GodotCSharp_AttachSceneAnimators(GodotScene gs, without Animator.Animated)")
		out.append("{")
		for entry in anim_scenes:
			out.append("    if (gs.scene == %d)" % int(entry.index))
			out.append("    {")
			for part in PurrBuildAnimator.components(entry.desc):
				out.append("        this.Add(%s);" % part)
			out.append("    }")
		out.append("}")
		out.append("")
	var uses_visibility := game_text.contains("Chunks.") or game_text.contains("Visibility")
	if phys_mode == "2d" and all_bodies.any(func(b: Dictionary) -> bool: return b.get("animatable", false)):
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
	PurrLower.keep_mesh_fields(_mesh_fields)
	_mesh_fields = {}
	var lower := PurrLower.new()
	lower.flat = phys_mode == "2d"
	# (what the lines that make a scene are given of its root, in the game's text, meets the same bodies: _spawned_values)
	const APART := "\n@@spawned@@\n"
	var spawned_with := _scene_values.keys().filter(func(key: String) -> bool: return _scene_values[key] is String)
	var text := PurrLowerLayers.resolve(lower, "\n".join(out) + "\n" + "".join(spawned_with.map(func(key: String) -> String: return APART + _scene_values[key])), _layers_in_code(game_text))
	var each := text.split(APART)
	text = each[0]
	for i in spawned_with.size():
		_scene_values[spawned_with[i]] = each[i + 1]
	for e in lower.errors:
		diagnostics.append(e.merged({"severity": "error", "notes": []}))
	return text


# What a C# game's code does of collision layers, for PurrLowerLayers.resolve: Lowerer.Godot.cs says a query's mask that may
# leave layer 1 out in a line, `// @layers masks`
static func _layers_in_code(game_text: String) -> Dictionary:
	var sets := game_text.contains("Godot.SetLayer(") or game_text.contains("Godot.SetMask(")
	return {"kept": sets or game_text.contains("Godot.Layers"), "masked": game_text.contains("// @layers masks"), "tagged": sets}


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
		"joint": func(j: Dictionary, bodies: Dictionary, over: String) -> PackedStringArray: return _joint_lines(j, bodies, false, over),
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
		"links": _link_lines,
	})


# A scene's joint (PurrLowerJoints), refused as a GDScript game's is; `under`: a scene code makes (_spawn_parts); `over`: the
# node it goes with, "" for none
func _joint_lines(j: Dictionary, bodies: Dictionary, under := false, over := "") -> PackedStringArray:
	var lower := PurrLower.new()
	lower._file = j.get("scene", "")
	var out := PackedStringArray()
	for line in PurrLowerJoints.lines(lower, j, bodies, "this" if under else "", over):
		out.append(line)
	for e in lower.errors:
		diagnostics.append(e.merged({"severity": "error", "notes": []}))
	return out


var _under := false   # code adds a scene it makes under another node (Lowerer.Godot.Hierarchy.cs, GodotAddedUnder)
var _puts_under := false   # a body there is put by where that has it (PurrLowerScene.put_under)
var _takes := false   # a body goes with the node it's under (PurrLowerCarried)
static var _sharded := false   # the world is split between servers by place (`shards = true`)
# PurrLower, which writes a GDScript game's bodies: a mesh or a height map it writes to a file is the whole build's
static var _mesh_fields := {}
static var _mesh_files := {}
static var _navigation := PurrBuildNavigation.new()   # the NavigationRegion3Ds of the match's scenes


static func _writer() -> PurrLower:
	var lower := PurrLower.new()
	lower.mesh_fields = _mesh_fields
	lower.mesh_files = _mesh_files
	lower.navigation = _navigation
	lower.shapes_sized = _shapes_sized
	lower.turns = _turns
	lower.sharded = _sharded
	lower.moves.gives = _gives
	return lower


# What puts the root of a scene code makes at its `place` and `turn`, the text of where the code says: its body and the
# first shape of each kind (the others: _parts_beside)
static func _body_components(n: Dictionary) -> PackedStringArray:
	return PackedStringArray(_writer()._place(n, n.get("place", "position"), n.get("turn", "rotation")))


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


# A component's fields with the nodes dragged into some of them, each by the variable it's spawned in
func _linked_fields(cc: Dictionary, names: Dictionary, links_only := false) -> Dictionary:
	var given: Dictionary = {} if links_only else cc.fields.duplicate()
	for field in cc.links:
		var held = cc.links[field]
		# Said to be the field's class: a scene's root, `this`, isn't known to have it
		var type: String = _link_types.get(cc.get("class", ""), {}).get(field, "").trim_prefix("List<")
		var said := "%s" if not type.begins_with("Entity<") else type.substr(0, type.find(">") + 1) + "(%s)"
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
	# A plain identity may cast rays against only unscripted scenery, and its RayCast nodes look with none there
	for group in [nodes, scenes, fixed]:
		for n in group:
			if not (n.body as Dictionary).is_empty() or n.has("ray"):
				return "2d" if n.flat else "3d"
	for scene in scenes:
		for n in scene.fixed:
			if not (n.body as Dictionary).is_empty():
				return "2d" if n.flat else "3d"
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


# The nodes under the root of the scene code makes as number `idx`, spawned as its root is: each where the root was put
# (its `position` and `rotation`), with its owner, and under it (a body in the world: Godot_PartsGo), then the
# nodes in fields, and the joints. [] for a scene that has none. As PurrLower._nest does for a GDScript game.
func _spawn_parts(idx: int, s: Dictionary) -> PackedStringArray:
	var linked: Array = s.root.get("chain_comps", []).filter(func(cc: Dictionary) -> bool: return not cc.links.is_empty())
	# The root's SimulatedComponent children: their components on the root's entity, which the code that made it can't
	# set (Lowerer.Godot.Nodes.cs spawns the root with its own classes')
	var root_comps := _all_chain_comps({"components": s.root.get("components", [])})
	var at_root := {"path": ".", "body": s.body, "flat": s.flat, "scale": s.get("scale", Vector2.ONE if s.flat else Vector3.ONE), "class": s.get("class", ""), "chain_comps": s.root.get("chain_comps", []),
		"components": s.root.get("components", []), "off": s.root.get("off", {})}
	var its_navigation := _navigation.of_made_root(s.path)
	if s.nodes.is_empty() and s.fixed.is_empty() and s.joints.is_empty() and linked.is_empty() and root_comps.is_empty() and not PurrLowerShape.any(at_root) \
			and its_navigation.is_empty():
		return PackedStringArray()
	var flat: bool = s.flat
	var box := "Box2D" if flat else "Box3D"
	var body: bool = not (s.body as Dictionary).is_empty()
	# One whose class is a plain node's is made with a Transform (GodotCSharp_GiveSceneBodies)
	var by_body: bool = body and _made_with_body(s)
	var above_root: bool = body and _over(s)
	var out := PackedStringArray()
	var one: Variant = Vector2.ONE if flat else Vector3.ONE
	if above_root and by_body:
		out.append("this.Add(Transform { localPosition = %s, localRotation = %s, localScale = %s });" % [
			"float3(position.x, position.y, 0.0)" if flat else "position",
			"quaternion.AxisAngle(float3(0.0, 0.0, 1.0), rotation)" if flat else "rotation",
			"float3(%s, %s, 1.0)" % [PurrLower._float(at_root.scale.x), PurrLower._float(at_root.scale.y)] if flat else PurrLower._float3(at_root.scale)])
	for its in its_navigation:
		out.append("this.Add(%s);" % its)
	var part := func(node: int) -> String: return "GodotPart { root = this, node = %d }" % (node + idx * PurrLower.PART_SCENE if node >= 0 else -1)
	var index := {}   # the path of each node the runner shows: its place among them, scenery's -1
	for i in s.nodes.size():
		index[s.nodes[i].path] = i
	var params := PackedStringArray()
	var lower := _writer()
	out.append_array(PurrLowerScene.lines(lower, _scenery(s.fixed) + s.nodes + s.joints.filter(func(j: Dictionary) -> bool: return j.joint.get("flat", false) == flat), _says({
		"held": func(_n: Dictionary) -> bool: return true,
		"node_of": func(n: Dictionary) -> String: return part.call(n.get("contact_node", -1) if n.has("scenery") else index[n.path]),
		"shape_of": func(path: String) -> String: return part.call(s.shape_parts[path] if path != "" else -1),
		"links": func(n: Dictionary, names: Dictionary) -> PackedStringArray:
			return _link_lines(n, names) if n.path != "." else _root_links(linked, root_comps, names, params),
		"joint": func(j: Dictionary, bodies: Dictionary, over: String) -> PackedStringArray: return _joint_lines(j, bodies, true, over),
		"owned": func(n: Dictionary) -> bool: return not n.has("scenery"),
	}), {"name": "this", "node": at_root, "owner": "owner.player", "size": at_root.scale if by_body else one}))
	s["carried"] = above_root or lower._carries
	_takes = _takes or lower.carried
	_parts_hold = _parts_hold or lower.parts_hold
	var place := PackedStringArray()
	if _under and not by_body:   # What it was added under, which it isn't yet as this runs
		var reads := RegEx.create_from_string("\\b(position|rotation|across|down)\\b(?! = )").search("\n".join(out)) != null
		if reads:
			place.append("    " + _put_under("transform", flat))
			_puts_under = true
		if flat:
			place.append("    " + PurrLowerScene.AXES[0])
			place.append("    " + PurrLowerScene.AXES[1])
	elif flat:
		place.append("    var position = %s;" % ("body.position" if by_body else "float2(transform.localPosition.x, transform.localPosition.y)"))
		place.append("    var rotation = %s;" % ("body.angle" if by_body else "2.0 * Math.Atan2(transform.localRotation.value.z, transform.localRotation.value.w)"))
		for axis in PurrLowerScene.AXES:
			place.append("    " + axis)
	else:
		place.append("    var position = %s;" % ("body.position" if by_body else "transform.localPosition"))
		place.append("    var rotation = %s;" % ("body.rotation" if by_body else "transform.localRotation"))
	# Only what the lines read: a car's wheels go by the car, and a component by neither
	var read := "\n".join(out)
	for k in range(place.size() - 1, -1, -1):
		if place[k].contains("Godot_PutUnder"):
			if not params.has(", World world"):
				params.append(", World world")
			continue
		if RegEx.create_from_string("\\b%s\\b(?! = )" % place[k].get_slice(" ", 5)).search(read) == null:
			place.remove_at(k)
		else:
			read += place[k].get_slice(" = ", 1)
	var holds := "%s.Body body" % box if by_body else "Transform transform"
	if place.is_empty():
		holds = "with " + holds.get_slice(" ", 0)
	if not s.nodes.is_empty():
		if not params.has(", World world"):
			params.append(", World world")
		place.append("    var owned = world.TryGet<Owner>(this, out var owner);")
	var head := PackedStringArray(["// What's under the root of %s, made with it" % s.path,
		"event(EarlySpawned) GodotCSharp_SpawnScene%d(GodotScene gs, %s%s)" % [idx, holds, "".join(params)],
		"{", "    if (gs.scene != %d) return;" % idx])
	return head + place + PackedStringArray(Array(out).map(func(line: String) -> String: return "    " + line)) + PackedStringArray(["}", ""])


# Whether something is where the body at a made scene's root is, which so has a Transform that follows it (Godot_FollowBody): a
# simulated node under it, or a NavMesh
func _over(s: Dictionary) -> bool:
	return PurrLowerCarried.any_under_root(s.nodes + s.fixed) or _navigation.of_made(s.path) != ""


# The `ProcessMode` of the root of a scene code makes, as the scene has it, and whether its body stays while it's off
static func _modes_of(s: Dictionary) -> Array:
	return PurrLowerOff.components(s.root, {"mode": s.root.get("off", {}).get("mode", 0), "between": 0}, true)


# Whether the root of a scene code makes is spawned with its body: its class is a body's own (_typed_body)
static func _made_with_body(s: Dictionary) -> bool:
	return s.get("typed_body", s.body.get("type", "") != "Static")


# What the Spawn of a scene's root is given of its body, for with_scene_values: the body's settings and a character's in the
# functions purr-cs reads them from, which the code sets its own values over, and the rest on the line itself
func _spawned_values(i: int, s: Dictionary) -> void:
	var settings := {}
	for given in PurrLower.body_settings_2d(s.body) if s.flat else PurrLower.body_settings_3d(s.body):
		settings[given[0]] = given[1]
	_scene_values["%d Box%s.Body" % [i, "2D" if s.flat else "3D"]] = settings
	var more := []
	for comp in _body_components(s).slice(1):
		if comp.begins_with("Godot.Character"):
			_scene_values["%d %s" % [i, comp.get_slice(" ", 0)]] = comp
		elif comp != "Vehicles.Vehicle":   # (the line has it)
			more.append(comp)
	_put_on(i, more)


# ...and each of these on the line, a comma before it as the marks of its layers are read with (PurrLowerLayers.resolve)
func _put_on(i: int, components: Array) -> void:
	var key := "%d @more" % i
	if not components.is_empty():
		_scene_values[key] = _scene_values.get(key, "") + "".join(components.map(func(c: String) -> String: return ", " + c))


# The line that says where the root of a made scene is in the world, by its Transform `at` and what it was added under
static func _put_under(at: String, flat: bool) -> String:
	return "Godot_PutUnder(world, world.TryGet<GodotUnder>(this, out var under) ? under.node : default, %s, out var position, out var rotation);" % (
		"%s.localPosition.xy, 2.0 * Math.Atan2(%s.localRotation.value.z, %s.localRotation.value.w)" % [at, at, at] if flat else "%s.localPosition, %s.localRotation" % [at, at])


# What a made scene's root is given once what is under it is there: its SimulatedComponent children's components, and the
# nodes in its own classes' fields, but in those the code that made it set. `params` gets the parameters the lines read
func _root_links(linked: Array, comps: Array, names: Dictionary, params: PackedStringArray) -> PackedStringArray:
	var out := PackedStringArray()
	for cc in comps:
		out.append("this.Add(%s);" % _component(cc["class"], _linked_fields(cc, names)))
	for k in linked.size():
		params.append(", mut %s held_%d" % [linked[k]["class"], k])
		var given := _linked_fields(linked[k], names, true)
		for field in given:
			var unset := "held_%d.%s.count == 0" % [k, field] if linked[k].links[field] is Array else "held_%d.%s == default" % [k, field]
			out.append("if (%s) held_%d.%s = %s;" % [unset, k, field, given[field]])
	return out


# The bodies of the scenes code makes whose root's class is a plain node's (SimulatedIdentity on a RigidBody3D, or on a
# wall): the code made each with a Transform where it put it, and the scene has its body, there. The Transform stays
# for simulated nodes under it (Godot_FollowBody)
func _give_bodies(made: Array, dim: String) -> PackedStringArray:
	var out := PackedStringArray()
	for entry in made:
		var s: Dictionary = entry.scene
		if _made_with_body(s):
			continue
		if out.is_empty():
			out.append("event(EarlySpawned) GodotCSharp_GiveSceneBodies%s(GodotScene gs, Transform tr, %swithout Box%s.Body)" % [dim, "World world, " if _under else "", dim])
			out.append("{")
		var n := {"body": s.body, "flat": s.flat, "scale": s.scale,
			"place": "position" if _under else "tr.localPosition.xy" if s.flat else "tr.localPosition",
			"turn": "rotation" if _under else "2.0 * Math.Atan2(tr.localRotation.value.z, tr.localRotation.value.w)" if s.flat else "tr.localRotation"}
		out.append("    if (gs.scene == %d)" % entry.index)
		out.append("    {")
		var carries := _over(s)
		if _under:   # (a body is in the world, under nothing)
			_puts_under = true
			out.append("        " + _put_under("tr", s.flat))
			out.append("        this.SetParent(default%s);" % ("" if carries else ", false"))
		if not carries:
			out.append("        this.Remove(Transform);")
		for comp in _body_components(n):
			out.append("        this.Add(%s);" % comp)
		for part in _parts_beside(s):
			out.append("        Spawn(%s);" % (part % "this"))
		out.append("    }")
	if not out.is_empty():
		out.append_array(["}", ""])
	return out


# The shapes beside a body's own, each the components of the part it is, with %s for the body
static func _parts_beside(n: Dictionary) -> Array:
	if (n.body as Dictionary).is_empty():
		return []
	return _writer()._parts(n).map(func(part: Array) -> String:
		return "Box%s.Part { of = %%s }, %s" % ["2D" if n.flat else "3D", ", ".join(part).replace("%", "%%")])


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
		lower._classes[cls] = {"base": "SimulatedIdentity2D" if n.flat else "SimulatedIdentity", "chain": chain, "file": ""}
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
		TYPE_VECTOR2I, TYPE_VECTOR3I, TYPE_VECTOR4, TYPE_COLOR:
			return PurrLower._value(val)
	return ""


# A `double`'s digits, with the `d` without which Purr reads a float
static func _field_double(v: float) -> String:
	return String.num_scientific(v) + "d" if is_finite(v) else PurrLower._float(v)


static var _gives := false   # Whether code puts a node there is under another (PurrLowerCarried.moves)
static var _parts_hold := false   # Whether a node under a made root has others go with it (PurrLower.parts_hold)
static var _turns := false   # Whether a node of the match is ever disabled, by code or as its scene is saved (PurrLowerOff)
static var _shapes_sized := false   # Whether the game's code moves or resizes a collision shape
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
