## The game's own Resources (.tres files) as the match names them: a field, a command or an event has one as the number of its row
## in the build (purr_build_resources.gd). This machine's code is given the project's own Resource, loaded as it's first shown,
## and what it sends is turned into the row's number by the Resource's path
extends RefCounted

var _runner: Node         # Without its type: the runner names this script
var _rows := {}           # a class's name in the match: {a row's name: its path} (godot.json's `rows`)
var _paths := {}          # ...: {a row's number: its path}
var _numbers := {}        # ...: {a path: its row's number}
var _loaded := {}         # ...: {a row's number: the Resource}
var _holders := {}        # the scenes and Resources that have one within them, kept so that it can be found by its path


func _init(runner: Node) -> void:
	_runner = runner


## Another build's: its rows may be other files, and the files may have changed
func next_build(rows: Dictionary) -> void:
	_rows = rows
	for all: Dictionary in [_paths, _numbers, _loaded, _holders]:
		all.clear()


## Whether the match has any: nothing sent needs a look otherwise
func any() -> bool:
	return not _rows.is_empty()


func _index(type: String) -> bool:
	if _paths.has(type):
		return true
	if not _rows.has(type) or _runner.schema == null:
		return false
	_paths[type] = {}
	_numbers[type] = {}
	_loaded[type] = {}
	for its: Dictionary in _runner.schema.enums:
		if its.name == type:
			for i in its.members.size():
				var path: String = _rows[type].get(its.members[i], "")
				if path != "":
					_paths[type][int(its["values"][i])] = path
					_numbers[type][path] = int(its["values"][i])
	return true


## The Resource that is row `number` of `type`, null for none
func shown(type: String, number: int) -> Resource:
	if number == 0 or not _index(type):
		return null
	if not _loaded[type].has(number):
		_loaded[type][number] = _load(_paths[type].get(number, ""))
	return _loaded[type][number]


func _load(path: String) -> Resource:
	# One within a scene or another Resource has a path only while that is loaded
	var file := path.get_slice("::", 0)
	if file != path and not _holders.has(file) and ResourceLoader.exists(file):
		_holders[file] = load(file)
	var its: Resource = load(path) if path != "" and (file != path or ResourceLoader.exists(path)) else null
	if its == null:
		push_error("Purr: can't load %s, which the match has. Build the game again after moving or renaming a Resource." % path)
	return its


## `values` for `fields` of the schema's, each Resource as its row's number. null where the match has none of one, which is said
func sent(fields: Array, values: Array) -> Variant:
	var out := values.duplicate()
	for i in mini(fields.size(), values.size()):
		out[i] = _sent(fields[i], values[i])
		if out[i] is Object and out[i] is Resource:
			push_error("Purr: %s isn't one of the match's Resources. Save it as a .tres file in the project, and build the game again." % (
				out[i].resource_path if out[i].resource_path != "" else "a Resource made while the game runs"))
			return null
	return out


## ...and an input's, by its fields' names
func sent_named(fields: Array, values: Dictionary) -> Dictionary:
	var out := values.duplicate()
	for f: Dictionary in fields:
		if values.has(f.name):
			var one: Variant = sent([f], [values[f.name]])
			out[f.name] = one[0] if one != null else 0
	return out


func _sent(f: Dictionary, v: Variant) -> Variant:
	_runner.schema._code_of(f)   # (which says what it holds)
	if f.get("what", "") == "enum" and _index(str(f.get("type", ""))):
		if v == null or v is String:   # none, as C# sends it
			return 0
		return _numbers[f.type].get((v as Resource).resource_path, v) if v is Resource else v
	if v is Array and f.has("holds"):
		var out := []
		for one: Variant in v:
			out.append(_sent(f.holds, one))
			if out[-1] is Object and out[-1] is Resource:
				return out[-1]
		return out
	if v is Dictionary and f.get("what", "") == "struct":
		var out: Dictionary = v.duplicate()
		for g: Dictionary in _runner.schema.types[int(f.ref)].get("fields", []):
			if out.has(g.name):
				out[g.name] = _sent(g, out[g.name])
				if out[g.name] is Object and out[g.name] is Resource:
					return out[g.name]
		return out
	return v
