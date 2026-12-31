## The objects of a game's data classes (`class Slot:` in a simulated script) for this machine's code: the match and a
## worker keep one as its values, a Dictionary by field, and a script reads and passes the object. What the classes are,
## and which variables hold one, is godot.json's `data` (PurrLowerData.shown). A type is as the build names it:
## `Backpack_Slot`, `Array[Backpack_Slot]`, `Dictionary[int, Backpack_Slot]`, or `Backpack_Slot?` where null is one.
## A SimulatedComponent a variable is typed with is one too, `Entity:Stunnable`: the match gives the entity, which is the
## node's it is under, and the script is given the component.
## A player whose variable has another number than 0 for nobody (`var seeker := -1`) is one too, `Player:-1`: the match
## gives nobody as 0, and the script is given its own number.
class_name PurrData
extends RefCounted

## What puts a value in a variable, `write.call(object, name, value)`: the runner's, which knows the match's nodes. None
## for a worker's, which has no node.
var write := Callable()
## ...and what makes a dictionary's key, which may be a node, of the match's: `key.call(value)`
var key := Callable()
## ...and the component of an entity's node, by its class in the match: `component.call(value, class)`
var component := Callable()
## ...and the project's Resource that is a row of the match's: `resource.call(class, the row's number)`
var resource := Callable()

var _scripts := {}   # a class's name in the match: {script, path, name}
var _held := {}      # a script, or a class: the variables of its own that hold one, by name, and the type of each
var _known := {}     # ...with those of the scripts it extends (held_by)
var _returns := {}   # a worker that returns one: the type
var _signals := {}   # a signal that hands one on, or a field's change (`Changed<Rules.seeker>`): {the value's place, as text: type}
var _takes := {}     # a worker that is passed a player: {the parameter's place, as text: type}
var _missing := {}   # a class the scripts have no more, which is said once


## Reads godot.json's `data`
func read(data: Dictionary) -> void:
	_scripts.clear()
	_held.clear()
	_known.clear()
	_missing.clear()
	_returns = data.get("returns", {})
	_signals = data.get("signals", {})
	_takes = data.get("takes", {})
	var classes: Dictionary = data.get("classes", {})
	for type: String in classes:
		var path: String = classes[type].path
		var owner := load(path) as Script
		var script: Variant = owner
		for part: String in classes[type].name.split(".", false):   # (a .purr struct's may be in a namespace's class: Rules.Stats)
			script = (script as Script).get_script_constant_map().get(part) if script is Script else null
		if script is Script:
			_scripts[type] = {"script": script, "path": path, "name": classes[type].name.replace(".", "/")}
			if type.begins_with("Entity:"):
				_scripts[type].component = StringName(type.trim_prefix("Entity:"))
			elif classes[type].has("resource"):   # (the class whose rows it's one of: itself, or one it extends)
				_scripts[type].resource = classes[type].resource
		else:
			_missing[type] = true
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


## The types of a signal's values that hold one: {the value's place, as text: type}
func signalled(sig: String) -> Dictionary:
	return _signals.get(sig, {})


## The signals, and the changes, that hand one on
func signals() -> Array:
	return _signals.keys()


## A value of `type`, as the match or a worker has it, for this machine's code: `kept`, the object, list or dictionary a
## script already holds, given the values, or a new one
func made(type: String, v: Variant, kept: Variant = null) -> Variant:
	if type.ends_with("?") and v is Dictionary:
		type = type.trim_suffix("?")
		v = v.get("value") if v.get("ok", false) else null
	if v == null:
		return null
	if type.begins_with("Player:"):
		return type.trim_prefix("Player:").to_int() if v is int and v == 0 else v
	if type.begins_with("Array["):
		var one := type.trim_prefix("Array[").trim_suffix("]")
		var of_one := _typed(one)
		var list: Array = kept if kept is Array else Array([], of_one[0], of_one[1], of_one[2])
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
			var at = made(type.get_slice(",", 0).trim_prefix("Dictionary["), k)
			of[at] = made(one, v[k], had.get(at))
		return of
	if not _scripts.has(type):   # a value of any other type, beside one in a dictionary
		return null if _missing.has(type) else key.call(v) if key.is_valid() else v
	if _scripts[type].has("component"):
		return component.call(v, _scripts[type].component) if component.is_valid() else v
	if _scripts[type].has("resource"):   # (its row's number, 0 for none)
		return resource.call(_scripts[type].resource, v) if resource.is_valid() and v is int else null
	if not v is Dictionary:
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


## What a worker is passed for `values`: objects as `values_of` has them, and nobody as the match has it, 0
func given(worker: String, values: Array) -> Array:
	var out := values.map(values_of)
	for place: String in _takes.get(worker, {}):
		var i := place.to_int()
		if i < out.size():
			out[i] = _with_nobody(_takes[worker][place], out[i])
	return out


func _with_nobody(type: String, v: Variant) -> Variant:
	if type == "PlayerID" or type.begins_with("Player:"):
		return 0 if v is int and v < 0 else v
	type = type.trim_suffix("?")
	if _scripts.has(type) and v is Dictionary:   # an object of a data class, as values_of has it
		var fields: Dictionary = v.duplicate()
		var held := held_by(_scripts[type].script)
		for f: String in held:
			if fields.has(f):
				fields[f] = _with_nobody(held[f], fields[f])
		return fields
	if type.begins_with("Array[") and v is Array:
		return Array(v).map(func(one) -> Variant: return _with_nobody(type.trim_prefix("Array[").trim_suffix("]"), one))
	if type.begins_with("Dictionary[") and v is Dictionary:
		var out := {}
		for k in v:
			out[_with_nobody(type.get_slice(",", 0).trim_prefix("Dictionary["), k)] = _with_nobody(type.get_slice(",", 1).strip_edges().trim_suffix("]"), v[k])
		return out
	return v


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


const _VALUES := {"int": TYPE_INT, "PlayerID": TYPE_INT, "float": TYPE_FLOAT, "bool": TYPE_BOOL, "String": TYPE_STRING,
	"Vector2": TYPE_VECTOR2, "Vector3": TYPE_VECTOR3, "Vector2i": TYPE_VECTOR2I, "Vector3i": TYPE_VECTOR3I}


# A Dictionary of a data class, or of players, by a key
func _empty(of: String, one: String) -> Dictionary:
	var by := _typed(of)
	var to := _typed(one)
	return Dictionary({}, by[0], by[1], by[2], to[0], to[1], to[2])


# What a list or a dictionary of `type` is made with: [type, class, script]. One that isn't a script's own value (a node, an enum) is left any
func _typed(type: String) -> Array:
	if _scripts.has(type):
		return [TYPE_OBJECT, _scripts[type].script.get_instance_base_type(), _scripts[type].script]
	return [TYPE_INT if type.begins_with("Player:") else _VALUES.get(type, TYPE_NIL), &"", null]
