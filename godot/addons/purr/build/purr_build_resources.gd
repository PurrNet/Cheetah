## The game's own Resources as the match has them (docs/pages/scriptable-objects.md): each class is a Purr `data` type, and each
## .tres file of it a row, as is each that a scene or another Resource has within it. `resources.purr` has the rows, by names that
## say their paths, and `godot.json` the path of each, which the runner loads to show the project's own Resource
@tool
class_name PurrBuildResources
extends RefCounted

## The file beside game.purr that has the rows
const FILE := "resources.purr"
const KINDS := ["tres", "res"]

var paths := {}                        # a data type's name in the match -> {a row's name: its path}
var holds := {}                        # "Class.Field" -> [[where, the file, its scenes' paths], ...], as _scenes_held has a node's
var problems: Array[Dictionary] = []   # what is wrong with one a field holds
var _types := {}                       # a script's path, lowercase -> what the lowering said of its data type
var _rows := {}                        # a data type's name -> {a row's name: its line}
var _literal: Callable                 # (value, shape) -> its Purr, "" for one the type's own default stands for


## `types`: the manifest's `data`, {name, file, fields: [{name, shape}]}, a field with `said` where the match has another name for it
func _init(types: Array, literal: Callable) -> void:
	_literal = literal
	for type: Dictionary in types:
		_types[("res://" + str(type.file).replace("\\", "/").trim_prefix("res://").trim_prefix("/")).to_lower()] = type
		paths[type.name] = {}
		_rows[type.name] = {}


## Every file of the project's that is one: a path worked out as the game runs may name it, and another file's row too
func find() -> void:
	if _types.is_empty():
		return
	for path: String in files():
		if Array(ResourceLoader.get_dependencies(path)).any(func(of: String) -> bool: return _types.has(PurrBuild._path_of(of).to_lower())):
			var its := load(path)
			if its != null:
				row(its)


## Lets go of what made the values, once every row is read
func let_go() -> void:
	_literal = Callable()


## The project's Resource files, in one order on every machine
static func files() -> Array:
	var out := []
	PurrBuild._scene_files("res://", out, KINDS)
	out.sort()
	return out


## A Resource's row, `Game.WeaponData.Row_weapons__sword`, "default" for none and for one of another class
func row(its: Resource) -> String:
	var script := its.get_script() as Script if its != null else null
	var type: Dictionary = _types.get(script.resource_path.to_lower(), {}) if script != null else {}
	if type.is_empty():
		var base := script.get_base_script() if script != null else null
		while base != null and not _types.has(base.resource_path.to_lower()):
			base = base.get_base_script()
		if base != null:
			var of: String = _short(_types[base.resource_path.to_lower()])
			_problem("Purr: a field holds %s, whose class (%s) extends %s, and the match only has Resources of the class the field names. Give it one of class %s, or put what both classes have in %s, with an enum that says which kind each is." % [
				its.resource_path if its.resource_path != "" else "a Resource", script.resource_path.get_file(), of, of, of])
		return "default"
	if its.resource_path == "":
		_problem(("Purr: a field holds a %s that is in no file, so the match can't name it. Save it as a .tres file, or turn off Local to Scene "
			+ "under its Resource section in the Inspector, and build again.") % _short(type))
		return "default"
	var called := PurrLowerScene.name_of(its.resource_path, "Row_", ".tres")
	var of := "%s.%s" % [type.name, called]
	if paths[type.name].has(called):
		return of
	paths[type.name][called] = its.resource_path   # (known before its fields are read: two may name each other)
	var has := {}
	for p in its.get_property_list():
		has[str(p.name)] = true
	var fields := PackedStringArray()
	for f: Dictionary in type.fields:
		if not has.has(f.name):   # The C# isn't built with it yet: the type's default is the script's
			continue
		var value: Variant = its.get(f.name)
		var scenes := _scenes_in(value)
		if not scenes.is_empty():
			holds.get_or_add("%s.%s" % [type.name, f.name], []).append([its.resource_path.get_file(), its.resource_path, scenes])
		var said: String = _literal.call(value, int(f.shape))
		if said != "":
			fields.append("%s = %s" % [f.get("said", f.name), said])
	_rows[type.name][called] = "data %s %s { %s }" % [type.name, called, ", ".join(fields)] if not fields.is_empty() else "data %s %s { }" % [type.name, called]
	return of


# A type's name as its script has it
static func _short(type: Dictionary) -> String:
	return str(type.name).get_slice(".", str(type.name).get_slice_count(".") - 1)


func _problem(message: String) -> void:
	var said := {"file": "", "line": 0, "col": 0, "severity": "error", "code": "", "notes": [], "message": message}
	if not problems.has(said):
		problems.append(said)


static func _scenes_in(value: Variant) -> PackedStringArray:
	var out := PackedStringArray()
	for one: Variant in value if value is Array else [value]:
		if one is PackedScene and one.resource_path != "":
			out.append(one.resource_path)
	return out


## The rows, and for each of `found` (types' names) the function that gives one by the path of its file
func text(found: Array) -> String:
	var out := PackedStringArray(["// Generated from the project's Resources by Purr's Godot addon. Do not edit.", ""])
	for type: String in _rows:
		var names: Array = _rows[type].keys()
		names.sort()
		for called: String in names:
			out.append(_rows[type][called])
	if not found.is_empty():
		out.append_array(["", "namespace GodotResources", "{"])
		for type: String in found:
			out.append("    %s %s(string path)\n    {" % [type, type.replace(".", "_")])
			var names: Array = paths.get(type, {}).keys()
			names.sort()
			for called: String in names:
				if not "::" in paths[type][called]:   # (one within a scene has no path of its own that code would write)
					out.append("        if (path == %s) return %s.%s;" % [JSON.stringify(paths[type][called]), type, called])
			out.append("        Debug.Log($\"Purr: no %s is saved at \\\"{path}\\\", so there is none to load\");" % type.get_slice(".", type.get_slice_count(".") - 1))
			out.append("        return default;\n    }")
		out.append("}")
	return "\n".join(out) + "\n"


## The files code may load by a path, which an export must have: those `named` in it (as `missing` has them), and every one of
## the types in `found`, whose paths are worked out as the game runs
func loaded(named: Array, found: Array) -> Array:
	var out := named.map(func(its: Dictionary) -> String: return str(its.path).get_slice("::", 0))
	for type: String in found:
		out.append_array(paths.get(type, {}).values().filter(func(path: String) -> bool: return not "::" in path))
	var once := {}
	for path: String in out:
		once[path] = true
	out = once.keys()
	out.sort()
	return out


## What is wrong with those code loads by a path (`named`: {path, of (the class), made (the line), file, line})
func missing(named: Array) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	for its: Dictionary in named:
		if its.path in paths.get(its.of, {}).values():
			continue
		var type: String = str(its.of).get_slice(".", str(its.of).get_slice_count(".") - 1)
		out.append({"file": "res://" + str(its.file).replace("\\", "/").trim_prefix("/"), "line": int(its.line), "col": 0, "severity": "error", "code": "", "notes": [],
			"message": ("Purr: %s isn't a %s, which `%s` asks for. Load one that is." if ResourceLoader.exists(its.path)
				else "Purr: there's no %s, which `%s` asks for (a %s). Save the Resource there, or name one the project has (paths start with res:// and keep the file's case).")
				% ([its.path, type, its.made] if ResourceLoader.exists(its.path) else [its.path, its.made, type])})
	return out
