## The game's own Resources as the match has them (docs/pages/scriptable-objects.md): each class is a Purr `data` type, and each
## .tres file of it a row, as is each that a scene or another Resource has within it. `resources.purr` has the rows, by names that
## say their paths, and `godot.json` the path of each, which the runner loads to show the project's own Resource. Classes that
## extend one another are one data type, the one at the root's, whose rows say by a number (`purrClass`) which class each is of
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
var _classes := {}                     # a class's name in the match -> the same
var _numbers := {}                     # a data type's name -> {a row's name: its class's number}, of those with classes under one
var _rows := {}                        # a data type's name -> {a row's name: its line}
var _literal: Callable                 # (value, shape) -> its Purr, "" for one the type's own default stands for


## `types`: the manifest's `data`, {name, file, fields: [{name, shape}]}: a field has `said` where the match has another name for it
## and `of` where it's another class's, which this one extends. A class with others above or under it has its data type (`row`), its
## number and the last of those under it (`number`, `last`)
func _init(types: Array, literal: Callable) -> void:
	_literal = literal
	for type: Dictionary in types:
		var file := "res://" + str(type.file).replace("\\", "/").trim_prefix("res://").trim_prefix("/")
		if not _types.has(file.to_lower()) or file.get_file().get_basename() == _short(type.name):   # (Godot's class of a file is the one named as it is)
			_types[file.to_lower()] = type
		_classes[type.name] = type
		for all: Dictionary in [paths, _rows, _numbers]:
			all[type.get("row", type.name)] = {}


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
	while script != null and not _types.has(script.resource_path.to_lower()):
		script = script.get_base_script()
	var type: Dictionary = _types[script.resource_path.to_lower()] if script != null else {}
	if type.is_empty():
		return "default"
	if script != its.get_script():   # (what its own class has and does would be lost)
		var own: String = its.get_script().resource_path
		var unnamed := {"file": own if own != "" else its.resource_path, "line": 1 if own != "" else 0, "col": 0, "severity": "error", "code": "", "notes": [],
			"message": ("Purr: a field holds %s, whose script extends %s and isn't a class the match knows. Give the script a `class_name` "
			+ "that no other class has, and build again.") % [its.resource_path if its.resource_path != "" else "a Resource", _short(type.name)]}
		if not problems.has(unnamed):
			problems.append(unnamed)
		return "default"
	if its.resource_path == "":
		var said := {"file": "", "line": 0, "col": 0, "severity": "error", "code": "", "notes": [],
			"message": ("Purr: a field holds a %s that is in no file, so the match can't name it. Save it as a .tres file, or turn off Local to Scene "
			+ "under its Resource section in the Inspector, and build again.") % _short(type.name)}
		if not problems.has(said):
			problems.append(said)
		return "default"
	var called := PurrLowerScene.name_of(its.resource_path, "Row_", ".tres")
	var data: String = type.get("row", type.name)
	var of := "%s.%s" % [data, called]
	if paths[data].has(called):
		return of
	paths[data][called] = its.resource_path   # (known before its fields are read: two may name each other)
	var has := {}
	for p in its.get_property_list():
		has[str(p.name)] = true
	var fields := PackedStringArray()
	if type.has("number"):
		_numbers[data][called] = int(type.number)
		fields.append("purrClass = %d" % int(type.number))
	for f: Dictionary in type.fields:
		if not has.has(f.name):   # The C# isn't built with it yet: the type's default is the script's
			continue
		var value: Variant = its.get(f.name)
		var scenes := _scenes_in(value)
		if not scenes.is_empty():
			holds.get_or_add("%s.%s" % [f.get("of", type.name), f.name], []).append([its.resource_path.get_file(), its.resource_path, scenes])
		var said: String = _literal.call(value, int(f.shape))
		if said != "":
			fields.append("%s = %s" % [f.get("said", f.name), said])
	_rows[data][called] = "data %s %s { %s }" % [data, called, ", ".join(fields)] if not fields.is_empty() else "data %s %s { }" % [data, called]
	return of


# A class's name as its script has it
static func _short(name: String) -> String:
	return name.get_slice(".", name.get_slice_count(".") - 1)


# The names of the rows of a class and those under it, in order
func _rows_of(type: String) -> Array:
	var its: Dictionary = _classes.get(type, {})
	var data: String = its.get("row", type)
	var names: Array = paths.get(data, {}).keys()
	if its.has("number"):
		names = names.filter(func(called: String) -> bool: return _numbers[data][called] >= int(its.number) and _numbers[data][called] <= int(its.last))
	names.sort()
	return names


# ...and their paths
func _paths_of(type: String) -> Array:
	return _rows_of(type).map(func(called: String) -> String: return paths[_classes[type].get("row", type)][called])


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
			var data: String = _classes.get(type, {}).get("row", type)
			out.append("    %s %s(string path)\n    {" % [data, type.replace(".", "_")])
			for called in _rows_of(type):
				if not "::" in paths[data][called]:   # (one within a scene has no path of its own that code would write)
					out.append("        if (path == %s) return %s.%s;" % [JSON.stringify(paths[data][called]), data, called])
			out.append("        Debug.Log($\"Purr: no %s is saved at \\\"{path}\\\", so there is none to load\");" % _short(type))
			out.append("        return default;\n    }")
		out.append("}")
	return "\n".join(out) + "\n"


## The files code may load by a path, which an export must have: those `named` in it (as `missing` has them), and every one of
## the types in `found`, whose paths are worked out as the game runs
func loaded(named: Array, found: Array) -> Array:
	var out := named.map(func(its: Dictionary) -> String: return str(its.path).get_slice("::", 0))
	for type: String in found:
		out.append_array(_paths_of(type).filter(func(path: String) -> bool: return not "::" in path))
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
		if its.path in _paths_of(its.of):
			continue
		var type := _short(its.of)
		out.append({"file": "res://" + str(its.file).replace("\\", "/").trim_prefix("/"), "line": int(its.line), "col": 0, "severity": "error", "code": "", "notes": [],
			"message": ("Purr: %s isn't a %s, which `%s` asks for. Load one that is." if ResourceLoader.exists(its.path)
				else "Purr: there's no %s, which `%s` asks for (a %s). Save the Resource there, or name one the project has (paths start with res:// and keep the file's case).")
				% ([its.path, type, its.made] if ResourceLoader.exists(its.path) else [its.path, its.made, type])})
	return out
