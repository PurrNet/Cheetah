## The objects of a game's data classes (`class Slot:` in a simulated script) for this machine's code: the match and a
## worker keep one as its values, a Dictionary by field, and a script reads and passes the object. What the classes are,
## and which variables hold one, is godot.json's `data` (PurrLowerData.shown). A type is as the build names it:
## `Backpack_Slot`, `Array[Backpack_Slot]`, `Dictionary[int, Backpack_Slot]`, or `Backpack_Slot?` where null is one.
class_name PurrData
extends RefCounted

## What puts a value in a variable, `write.call(object, name, value)`: the runner's, which knows the match's nodes. None
## for a worker's, which has no node.
var write := Callable()
## ...and what makes a dictionary's key, which may be a node, of the match's: `key.call(value)`
var key := Callable()

var _scripts := {}   # a class's name in the match: {script, path, name}
var _held := {}      # a script, or a class: the variables of its own that hold one, by name, and the type of each
var _known := {}     # ...with those of the scripts it extends (held_by)
var _returns := {}   # a worker that returns one: the type


## Reads godot.json's `data`
func read(data: Dictionary) -> void:
	_scripts.clear()
	_held.clear()
	_known.clear()
	_returns = data.get("returns", {})
	var classes: Dictionary = data.get("classes", {})
	for type: String in classes:
		var path: String = classes[type].path
		var owner := load(path) as Script
		var script = owner.get_script_constant_map().get(classes[type].name) if owner != null else null
		if script is Script:
			_scripts[type] = {"script": script, "path": path, "name": classes[type].name}
		else:
			push_error("Purr: %s has no `class %s`, which the game was built with. Build the game again." % [path, classes[type].name])
	var held: Dictionary = data.get("held", {})
	for of: String in held:
		var script: Script = _scripts.get(of, {}).get("script") if classes.has(of) else load(of) as Script
		if script != null:
			_held[script] = held[of]


## The variables of a script, and of those it extends, that hold an object of a data class: by name, the type
func held_by(script: Script) -> Dictionary:
	if _held.is_empty() or script == null:
		return {}
	if not _known.has(script):
		var out := {}
		var at := script
		while at != null:
			out.merge(_held.get(at, {}))
			at = at.get_base_script()
		_known[script] = out
	return _known[script]


## The type a worker returns, "" where it holds no data class
func returned_by(worker: String) -> String:
	return _returns.get(worker, "")


## A value of `type`, as the match or a worker has it, for this machine's code: `kept`, the object, list or dictionary a
## script already holds, given the values, or a new one
func made(type: String, v: Variant, kept: Variant = null) -> Variant:
	if type.ends_with("?") and v is Dictionary:
		type = type.trim_suffix("?")
		v = v.get("value") if v.get("ok", false) else null
	if v == null:
		return null
	if type.begins_with("Array["):
		var one := type.trim_prefix("Array[").trim_suffix("]")
		var list: Array = kept if kept is Array else Array([], TYPE_OBJECT, &"RefCounted", _scripts.get(one, {}).get("script"))
		var had := list.size()
		list.resize(v.size())
		for i in v.size():
			list[i] = made(one, v[i], list[i] if i < had else null)
		return list
	if type.begins_with("Dictionary["):
		var one := type.get_slice(",", 1).strip_edges().trim_suffix("]")
		var of: Dictionary = kept if kept is Dictionary else _empty(type.get_slice(",", 0).trim_prefix("Dictionary["), one)
		var had := of.duplicate()
		of.clear()   # in the match's order
		for k in v:
			var at = key.call(k) if key.is_valid() else k
			of[at] = made(one, v[k], had.get(at))
		return of
	if not _scripts.has(type) or not v is Dictionary:
		return null
	var known: Dictionary = _scripts[type]
	# A new one has its fields' first values, and its `_init` isn't run: what it would be handed isn't known
	var out: Object = kept if kept is Object and kept.get_script() == known.script \
		else dict_to_inst({"@path": known.path, "@subpath": NodePath(known.name)})
	for f: String in v:
		if write.is_valid():
			write.call(out, StringName(f), v[f])
		else:
			_put(out, f, v[f])
	return out


## What a worker is passed for `v`: an object of a data class as its fields' values, in a list or a dictionary too
static func values_of(v: Variant) -> Variant:
	if v is Array and v.get_typed_builtin() in [TYPE_NIL, TYPE_OBJECT]:
		return v.map(values_of)
	if v is Dictionary and v.get_typed_value_builtin() in [TYPE_NIL, TYPE_OBJECT]:
		var out := {}
		for k in v:
			out[k] = values_of(v[k])
		return out
	if typeof(v) != TYPE_OBJECT or not is_instance_valid(v) or not v is RefCounted or not v.get_script() is GDScript:
		return v
	var fields := {}
	for p in v.get_script().get_script_property_list():
		if p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
			fields[p.name] = values_of(v.get(p.name))
	return fields


func _put(on: Object, field: String, v: Variant) -> void:
	var held := held_by(on.get_script())
	var now = on.get(field)
	if held.has(field):
		on.set(field, made(held[field], v, now))
	elif now is Array or now is Dictionary:
		now.assign(v)
	else:
		on.set(field, v)


const _KEYS := {"int": TYPE_INT, "String": TYPE_STRING, "Vector2i": TYPE_VECTOR2I, "Vector3i": TYPE_VECTOR3I}


# A Dictionary of a data class by a key. A key that isn't one of a script's own values (a node, an enum) is left any
func _empty(of: String, one: String) -> Dictionary:
	return Dictionary({}, _KEYS.get(of, TYPE_NIL), &"", null, TYPE_OBJECT, &"RefCounted", _scripts.get(one, {}).get("script"))
