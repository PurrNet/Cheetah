## The angles code sets on a node (`rotation`, `rotation_degrees`), which Godot keeps beside how the node is turned: a wheel's
## `rotation.x += turn` goes on past 90 degrees, and a door turned three rounds reads three rounds. How it's turned says
## neither, so where code reads back what it set, the match keeps the angles too (packages/godot/angles.purr). This finds
## which nodes those are. Every other node's are worked out from how it's turned, with nothing kept and its Purr as it was.
## What each function does with angles is gathered as it's lowered (`begin` marks its lines, the lines lowered say what of
## it is so), and `settle` works out from that and the scenes' nodes whose are kept: the game is lowered again where that
## isn't what it was lowered with. purr-cs gathers the same of a C# game's (Lowerer.Godot.Angles.cs), for `settle` too.
## `lower` is a PurrLower and `ctx` a PurrLowerCtx, neither named, as a cycle of names leaks the scripts at exit
@tool
class_name PurrLowerAngles
extends RefCounted

## A node's angles by Godot's names: whether in the world, and whether in degrees
const NAMES := {"rotation": [false, false], "rotation_degrees": [false, true], "global_rotation": [true, false],
	"global_rotation_degrees": [true, true]}
const PARTS := ["x", "y", "z"]
## A 2D node's angle read by a line of the lowering's own, to turn something by
const TURNS_BY := {"part": "a", "raw": false, "clamped": false, "to": [], "after": false, "whole": true, "copy": null}
## What puts nodes in a list or a dictionary: the last thing handed to it, but for `merge`
const ADDS := ["append", "push_back", "push_front", "insert", "append_array", "assign", "fill", "merge", "get_or_add"]
## What a function is handed them as
const OWN := "keptAngles"

## Whose angles are kept, by what names them: "Player" (a class's own), "Player.wheel" (the nodes in a field), "spin()0"
## (those handed to a function), "@Node3D" (any of Godot's own class)
var kept := {}
## What the code does with the angles of each: {sets: {part: whether it stays where how a node is turned says the same}, raw
## (the parts whose number is read as it is), clamped (those read only to be kept within bounds), asks (whether any is read,
## or one set beside the others), to (whose angles are set from them), own (by the class's own code), lets (Godot lets go of
## them there)}
var found := {}
## The nodes a field or a parameter has beside those the scenes set: {from: {names}, type: any of this one's where the code
## doesn't say ("" for a field, which then has none)}
var given := {}
## The scenes only a scene's fields name that have such nodes: they're read as the others are written, so the lowering after goes
## by it
var late := []
var _loose := {}   # functions named where nothing is called: anything may be handed to them
var _params := {}  # what each function does with an angle handed to it, by its class, name and place
var _setting := {}  # the game's functions that may set a node's angles, themselves or by what they call (_may_set)
var _names := {}   # what all functions of a name take and do (_of_names)
var _open := {}    # how many functions of each name and place _used_as is at, by "spin()0"
const DEEPEST := 30   # ...and where it goes no further, as GDScript's own stack ends at some 90 of them


## Before a game is lowered, or lowered again
func start() -> void:
	found = {}
	given = {}
	_loose = {}
	_params = {}
	_setting = {}
	_names = {}
	_open = {}


# What is asked for every call of a name, each worked out once: {types (_param_type), nodes (_handed), uses (_param_use)}. It's
# of the classes there are, so it starts again once PurrLower adds one
func _of_names(lower: RefCounted) -> Dictionary:
	if _names.is_empty() or _names.grown != lower._grown or not is_same(_names.of, lower._named):   # (or lowers the game again)
		_names = {"of": lower._named, "grown": lower._grown, "types": {}, "nodes": {}, "uses": {}}
	return _names


# ---------------------------------------------------------------------------
# What the lines lowered say

func _of(key: String) -> Dictionary:
	if not found.has(key):
		found[key] = {"sets": {}, "raw": {}, "clamped": {}, "asks": false, "to": {}, "own": false, "lets": false}
	return found[key]


## Whether the angles of any of the nodes `keys` names are kept
func keeps(keys: Array) -> bool:
	return keys.any(func(key: String) -> bool: return kept.has(key))


## Whose angles a line asks for or sets: what `begin` marked it with, or by the type of the node
static func keys_of(e: Dictionary, own: String, type := "") -> Array:
	if e.get("angle", {}).has("keys"):
		return e.angle.keys
	return [own] if own != "" else [type.substr(7) if type.begins_with("Entity:") else "@Node"]


func read(e: Dictionary, keys: Array, own: bool) -> void:
	var its: Dictionary = e.get("angle", {})
	if not its.has("part"):
		its = {"part": "", "raw": true, "clamped": false, "to": [], "after": false, "whole": false, "copy": null}
	for key: String in keys:
		var f := _of(key)
		f.own = f.own or own
		if its.copy != null:   # in a local, read and set a part at a time
			for line: Dictionary in its.copy.lines:
				if its.copy.back or not line.has("sets"):
					_note(f, line)
		elif its.whole:   # turned the same way, whichever its numbers are
			for to: String in its.to:
				f.to[to] = true
		else:
			_note(f, its)


func _note(f: Dictionary, its: Dictionary) -> void:
	for part: String in its.get("sets", {}):
		f.sets[part] = f.sets.get(part, true) and its.sets[part]
	if its.after:
		return
	for part: String in ([its.part] if its.part != "" else PARTS + ["a"]) if its.has("part") else its.get("parts", []):
		if its.raw:
			f.raw[part] = true
		elif its.clamped:
			f.clamped[part] = true
	f.asks = f.asks or its.get("asks", true)
	for key: String in its.get("to", []):
		f.to[key] = true


func set_by(s: Dictionary, keys: Array, own: bool) -> void:
	var its: Dictionary = s.get("angle", {"sets": {"x": false, "y": false, "z": false, "a": false}, "raw": false, "clamped": false, "asks": true, "after": false})
	for key: String in keys:
		var f := _of(key)
		f.own = f.own or own
		_note(f, its)


## Godot works a node's angles out anew from here on
func let_go(keys: Array, own: bool) -> void:
	for key: String in keys:
		var f := _of(key)
		f.own = f.own or own
		f.lets = true


# ---------------------------------------------------------------------------
# Whose are kept

static func _needs(f: Dictionary) -> bool:
	if f.sets.is_empty():
		return false
	if f.raw.keys().any(func(part: String) -> bool: return f.sets.has(part)):
		return true
	if f.clamped.keys().any(func(part: String) -> bool: return not f.sets.get(part, true)):
		return true
	return f.asks and not f.sets.get("x", true)


## Which nodes keep their angles, marked `angles` in place, and the names whose code goes by that: `nodes` are {n (the
## node), scene, path, classes (its classes' names), links ({"<Class>.<field>": paths}), native (Godot's class of it, "" where
## it's any with no body), flat}
static func settle(found: Dictionary, given: Dictionary, nodes: Array) -> Dictionary:
	if not found.values().any(func(f: Dictionary) -> bool: return not f.sets.is_empty()):
		return {}
	var at := {}      # "<scene> <path>": the node's number
	var linked := {}  # "<Class>.<field>": the numbers of the nodes the scenes set it to
	for i in nodes.size():
		at["%s %s" % [nodes[i].scene, nodes[i].path]] = i
	for node: Dictionary in nodes:
		for field: String in node.links:
			for path: String in node.links[field]:
				if at.has("%s %s" % [node.scene, path]):
					linked.get_or_add(field, {})[at["%s %s" % [node.scene, path]]] = true
	var named := {}   # each name: the numbers of the nodes it is
	for key: String in found:
		var here := {}
		var ways := [key]
		var seen := {}
		while not ways.is_empty():
			var way: String = ways.pop_back()
			if seen.has(way):
				continue
			seen[way] = true
			here.merge(linked.get(way, {}))
			if given.has(way):
				ways.append_array(given[way].from.keys())
				if given[way].type != "" and (given[way].from.is_empty() or given[way].get("loose", false)):
					ways.append(given[way].type)
			elif not way.contains("("):
				for i in nodes.size():
					if _is(nodes[i], way):
						here[i] = true
		named[key] = here.keys()
	var on: Array[Dictionary] = []   # all that the code does with each node's
	for node in nodes:
		on.append({"sets": {}, "raw": {}, "clamped": {}, "asks": false})
	for key: String in found:
		var f: Dictionary = found[key]
		for i: int in named[key]:
			for part: String in f.sets:
				on[i].sets[part] = on[i].sets.get(part, true) and f.sets[part]
			on[i].raw.merge(f.raw)
			on[i].clamped.merge(f.clamped)
			on[i].asks = on[i].asks or f.asks
	var keeping := {}
	for i in nodes.size():
		if _needs(on[i]):
			keeping[i] = true
	var names := {}
	var grown := not keeping.is_empty()
	while grown:
		grown = false
		for key: String in found:
			if not names.has(key) and named[key].any(func(i: int) -> bool: return keeping.has(i)):
				names[key] = true
				grown = true
		for key: String in found:
			var f: Dictionary = found[key]
			var all: bool = names.has(key) and f.own   # its own code is handed them, so each of the class has them
			var fed: bool = f.to.keys().any(func(to: String) -> bool: return names.has(to))   # what is set from them is kept
			if not all and not fed:
				continue
			for i: int in named[key]:
				if not keeping.has(i) and (all or not on[i].sets.is_empty()):
					keeping[i] = true
					grown = true
	for i: int in keeping:
		nodes[i].n["angles"] = true
	return names


# Whether a node is one of the class `name`, of the game's or, with an `@`, of Godot's own
static func _is(node: Dictionary, name: String) -> bool:
	if not name.begins_with("@"):
		return node.classes.has(name)
	var native := name.substr(1)
	if not ClassDB.class_exists(native) or ClassDB.is_parent_class("Node2D", native) and ClassDB.is_parent_class("Node3D", native):
		return true
	if native == "TileMapLayer":
		return node.n.has("tilemap")
	if native in ["Node2D", "Node3D", "CanvasItem"]:
		return node.flat == (native != "Node3D")
	if ClassDB.is_parent_class(native, "CollisionObject2D") or ClassDB.is_parent_class(native, "CollisionObject3D"):
		return node.native != "" and ClassDB.is_parent_class(node.native, native)
	if native in ["CollisionObject2D", "CollisionObject3D"]:
		return node.native != "" and node.flat == native.ends_with("2D")
	return node.native == "" and node.flat == ClassDB.is_parent_class(native, "Node2D")


## The nodes of a GDScript game for `settle`, `scenes` those of each scene, and one that stands for any other of each class
static func nodes_of(lower: RefCounted, scenes: Array) -> Array:
	var out := []
	for i in scenes.size():
		for n: Dictionary in scenes[i]:
			if not n.has("joint") and not n.has("wheel"):
				out.append({"n": n, "scene": i, "path": n.get("path", "."), "classes": lower._classes_on(n), "links": lower._links_on(n),
					"native": n.get("body", {}).get("native_class", ""), "flat": n.get("flat", false)})
	for cls: String in lower._classes:
		var base: String = lower._classes[cls].base
		if base != "SimulatedComponent":
			out.append({"n": {}, "scene": -1, "path": cls, "classes": lower._classes[cls].chain, "links": {}, "native": base.trim_prefix("Simulated") if lower.BASES[base] != "" else "", "flat": lower.put_flat(base)})
	return out


## Whose angles are kept, by what this lowering found, and the nodes marked
func settled(lower: RefCounted, scenes: Array) -> Dictionary:
	for key: String in given:
		if "(" in key and _loose.has(key.get_slice("(", 0)):
			given[key]["loose"] = true
	return settle(found, given, nodes_of(lower, scenes))


# ---------------------------------------------------------------------------
# What a function does with angles

## The component the angles are in, said in a line of its own where the game's text turns other nodes by them and no node of its
## scenes has it: its name is what brings the functions of packages/godot/angles.purr
static func named(text: String) -> PackedStringArray:
	var out := PackedStringArray()
	for one: Array in [["KeptAngle", "Godot\\.(Faced|ForgetAngle|Wrapped)\\("], ["KeptAngles", "Godot\\.(Angles|Turned|Forget)\\((?!%s\\b)" % OWN]]:
		if RegEx.create_from_string(one[1]).search(text) != null and RegEx.create_from_string("\\b%s\\b" % one[0]).search(text) == null:
			out.append("// No node of the scenes has a Godot.%s" % one[0])
	return out


## Marks every line of a function that asks for a node's angles or sets them, before it's lowered
func begin(ctx: RefCounted, stmts: Array) -> void:
	var walk := _Walk.new()
	walk.angles = self
	walk.lower = ctx.lower
	walk.cls = ctx.info.get("name", "")
	walk.flat_own = ctx.lower.put_flat(ctx.info.get("base", ""))
	walk.fname = ctx.fname
	walk.define(ctx.taken, ctx.kind == "helper" and not ctx.info.get("bound_sim", {}).has(ctx.fname))
	walk.gather(stmts)
	for again in 32:
		walk.asked = {}
		walk.copies = {}
		walk.fresh = {}
		walk.block(stmts)
		if walk.asked == walk.uses:
			break
		walk.uses = walk.asked
	walk.last = true
	walk.asked = {}
	walk.copies = {}
	walk.fresh = {}
	walk.block(stmts)
	walk.angles = null
	walk.lower = null


# Whether a call of the game's function `name` may set a node's angles, "" for one that's called by a Callable or by its name,
# and "@<signal>" for those that hear it
func _may_set(lower: RefCounted, name: String) -> bool:
	if _setting.is_empty():
		var does := {}    # each function's name: what `_look` finds in those of that name
		var any := {"sets": false, "calls": {}}
		for info: Dictionary in lower._classes.values() + lower._systems.values():
			for f: Dictionary in info.funcs:
				_look(f.body, does.get_or_add(f.name, {"sets": false, "calls": {}}))
			for b: Dictionary in info.bindings:
				if b.kind != "tick":
					does.get_or_add("@" + b.sig_name, {"sets": false, "calls": {}}).calls[b.fn] = true
					any.calls[b.fn] = true
		does[""] = any
		var grown := true
		while grown:
			grown = false
			for fn: String in does:
				if not does[fn].sets and does[fn].calls.keys().any(func(called: String) -> bool: return does.get(called, {}).get("sets", false)):
					does[fn].sets = true
					grown = true
		for fn: String in does:
			_setting[fn] = does[fn].sets
	return _setting.get(name, false)


# What a function's lines set and call. (`rotate` and `look_at` add to a 2D node's angle)
static func _look(node: Variant, does: Dictionary) -> void:
	if node is Array:
		for each: Variant in node:
			_look(each, does)
	if not node is Dictionary:
		return
	if node.get("k", "") == "assign":
		var t := _Walk.bare(node.target)
		if t.k == "attr" and t.name in PARTS:
			t = _Walk.bare(t.obj)
		if t.k in ["name", "attr"] and NAMES.has(_Walk._named(t)):
			does.sets = true
	elif node.get("k", "") == "call" and node.callee.k in ["name", "attr"]:
		var name := _Walk._named(node.callee)
		if name in ["rotate", "look_at"]:
			does.sets = true
		does.calls[_called(node.callee, name)] = true
	for part: String in node:
		if part != "toks" and (node[part] is Dictionary or node[part] is Array):
			_look(node[part], does)


# What a call runs, by what `_may_set` has it as
static func _called(callee: Dictionary, name: String) -> String:
	if name == "emit" and callee.k == "attr" and callee.obj.k in ["name", "attr"]:
		return "@" + _Walk._named(callee.obj)
	return "" if name in ["emit", "call", "callv", "call_deferred", "emit_signal"] else name


# One function's lines, gone through to see what each angle read is for. A use is {raw (its number counts as it is), deg
# (else it only turns something, in degrees or radians, null for either), to (whose angles it's set to), place (the part it's
# set to alone), clamp (the part it is kept within bounds for)}
class _Walk:
	extends RefCounted
	const RAW := {"raw": true, "deg": null, "to": [], "place": "", "clamp": ""}
	const NONE := {"raw": false, "deg": null, "to": [], "place": "", "clamp": ""}
	const TURNS := {"raw": false, "deg": false, "to": [], "place": "", "clamp": ""}   # in radians
	# How far from straight ahead a part may be for how a node is turned to say the same angle: about x short of straight up
	const WITHIN := {"x": 1.569, "y": 3.1415, "z": 3.1415, "a": 3.1415}
	# After these Godot works the angles out anew: a 3D node's, and any's
	const LETS_3D := ["global_translate", "translate", "translate_object_local", "rotate_x", "rotate_y", "rotate_z", "rotate", "rotate_object_local", "look_at"]
	const LETS := ["move_and_slide", "move_and_collide"]
	const LETS_SET := ["global_position", "quaternion"]

	var angles: PurrLowerAngles
	var lower: RefCounted
	var cls := ""
	var fname := ""
	var flat_own := false
	var defs := {}      # each local: [["is", what it's given] or ["in", what it's of] or ["key", whose node it is]]
	var typed := {}     # ...and its type
	var uses := {}      # what each is used for, as the last time through found
	var asked := {}     # ...and as this time does
	var copies := {}    # a local that holds a node's angles whole: the lines that read or set a part of it, and the node's
	var fresh := {}     # the nodes whose angles Godot has just worked out anew, by how the code names them
	var last := false
	var _runs := false  # the statement calls a function of the game's that may set angles

	func define(params: Array, helper: bool) -> void:
		for i in params.size():
			var p: Dictionary = params[i]
			typed[p.name] = p.type
			var type := type_key(p.type)
			if type == "":
				defs[p.name] = []
			elif helper:
				var key := "%s()%d" % [fname, i]
				angles.given.get_or_add(key, {"from": {}, "type": type})
				defs[p.name] = [["key", key]]
			else:
				defs[p.name] = [["key", type]]

	# The class a value of a type may be a node of, "" where it's no node
	func type_key(type: String) -> String:
		type = type.trim_prefix("Array[").trim_suffix("]") if type.begins_with("Array[") else type
		if type in ["", "Array", "Variant", "Object"]:
			return "@Node"
		if lower._classes.has(type):
			return type
		if lower.BASES.has(type):
			type = {"SimulatedIdentity": "Node3D", "SimulatedIdentity2D": "Node2D", "SimulatedComponent": "Node"}.get(type, type.trim_prefix("Simulated"))
		return "@" + type if ClassDB.class_exists(type) else ""

	func local(name: String) -> bool:
		return defs.has(name)

	# Every local, before any line is looked at
	func gather(node) -> void:
		if node is Array:
			for each in node:
				gather(each)
			return
		if not node is Dictionary:
			return
		match node.get("k", ""):
			"var":
				typed[node.name] = node.type
				defs.get_or_add(node.name, [])
				if node.value != null:
					defs[node.name].append(["is", node.value])
			"for":
				typed[node.name] = node.get("type", "")
				defs.get_or_add(node.name, []).append(["in", node.iter])
			"for_place":
				defs.get_or_add(node.name, [])
			"bind":
				defs.get_or_add(node.name, []).append(["key", "@Node"])
			"lambda":
				for p in node.params:
					typed[p.name] = p.type
					defs.get_or_add(p.name, []).append(["key", type_key(p.type) if type_key(p.type) != "" else "@Node"])
			"assign":
				var to := _list_of(node.target)
				if to.k == "name" and defs.has(to.id):
					defs[to.id].append(["is", node.value])
			"call":
				if node.callee.k == "attr" and node.callee.name in ADDS and not node.args.is_empty():
					var to := _list_of(node.callee.obj)
					if to.k == "name" and defs.has(to.id):
						defs[to.id].append(["is", _added(node)])
		for part in node:
			if part != "toks" and (node[part] is Dictionary or node[part] is Array):
				gather(node[part])

	# The list or dictionary a place is one of, or the place itself
	static func _list_of(e: Dictionary) -> Dictionary:
		var of := bare(e)
		return bare(of.obj) if of.k == "index" else of

	static func _added(e: Dictionary) -> Dictionary:
		return e.args[0] if e.callee.name == "merge" else e.args[-1]

	# -- Whose node an expression is

	func whose(e: Dictionary, seen := {}) -> Array:
		match e.k:
			"paren", "await":
				return whose(e.e, seen)
			"ternary":
				return _both(whose(e.a, seen), whose(e.b, seen))
			"binary":
				if e.op == "as":
					return _narrow(whose(e.l, seen), e.r.get("id", ""))
			"array":
				var all := []
				for item in e.items:
					all = _both(all, whose(item, seen))
				return all
			"name":
				if e.id == "self":
					return [cls] if cls != "" else ["@Node"]
				if defs.has(e.id):
					if seen.has(e.id):
						return []
					seen = seen.merged({e.id: true})
					var all := []
					for def: Array in defs[e.id]:
						all = _both(all, [def[1]] if def[0] == "key" else whose(def[1], seen))
					return _narrow(all, typed.get(e.id, ""))
				return _field(cls, e.id)
			"attr":
				for owner in _classes_of(whose(e.obj, seen)):
					if owner != "" and lower.declaring(owner, "fields", e.name) != "":
						return _field(owner, e.name)
			"index":
				return whose(e.obj, seen)
			"call":
				var name: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
				if name == "find_all" and e.args.size() == 1 and e.args[0].k == "name":
					var key := type_key(e.args[0].id)
					return [key] if key != "" else ["@Node"]
				if e.callee.k == "attr" and name in ["front", "back", "pop_back", "pop_front", "pop_at", "pick_random", "get", "duplicate", "slice", "filter", "values"]:
					return whose(e.callee.obj, seen)
				var runs: Array = lower.functions_named(name)
				if not runs.is_empty():
					var key := type_key(runs[0][1].ret)
					return [key if key != "" else "@Node"]
		return ["@Node"]

	func _field(owner: String, name: String) -> Array:
		var at: String = lower.declaring(owner, "fields", name) if owner != "" else ""
		return ["%s.%s" % [at, name]] if at != "" else ["@Node"]

	func _classes_of(keys: Array) -> Array:
		return keys.map(func(key: String) -> String:
			if _is_field(key):
				return type_key(_field_named(key).type)
			return _param_type(key) if "(" in key else key)

	# (A class of a .purr file has the namespace it's in before its name: "Duel.Shield")
	func _is_field(key: String) -> bool:
		return "." in key and not "(" in key and not lower._classes.has(key)

	func _field_named(key: String) -> Dictionary:
		return lower._classes[key.substr(0, key.rfind("."))].fields[key.substr(key.rfind(".") + 1)]

	func _param_type(key: String) -> String:
		var types: Dictionary = angles._of_names(lower).types
		if not types.has(key):
			var i := int(key.get_slice(")", 1))
			types[key] = ""
			for of: Array in lower.functions_named(key.get_slice("(", 0)):
				if i < of[1].params.size() and lower._classes.has(of[1].params[i].type):
					types[key] = of[1].params[i].type
					break
		return types[key]

	static func _both(a: Array, b: Array) -> Array:
		return a + b.filter(func(key: String) -> bool: return not a.has(key))

	# Any node at all is one of the type it's declared or cast to
	func _narrow(keys: Array, type: String) -> Array:
		var key := type_key(type)
		if type == "" or key == "" or not keys.any(func(k: String) -> bool: return k.begins_with("@")):
			return keys
		return _both(keys.filter(func(k: String) -> bool: return not k.begins_with("@")), [key])

	func flat_of(e) -> bool:
		if e == null:
			return flat_own
		for key: String in _classes_of(whose(e)):
			if lower._classes.has(key):
				return lower.put_flat(lower._classes[key].base)
			if key.begins_with("@") and ClassDB.class_exists(key.substr(1)):
				if ClassDB.is_parent_class(key.substr(1), "Node3D"):
					return false
				if ClassDB.is_parent_class(key.substr(1), "Node2D"):
					return true
		return lower.flat_places

	# How the code names a node, "" for one a call gives
	func text(e) -> String:
		if e == null:
			return "self"
		match e.k:
			"paren":
				return text(e.e)
			"name":
				return "self" if e.id == "self" else "self." + e.id if not local(e.id) else e.id
			"attr":
				return text(e.obj) + "." + e.name if text(e.obj) != "" else ""
		return ""

	static func bare(e: Dictionary) -> Dictionary:
		while e.k == "paren":
			e = e.e
		return e

	# Whether an expression is a node's angles: `rotation`, `wheel.rotation_degrees`
	func is_angles(e: Dictionary) -> bool:
		if e.k == "name":
			return NAMES.has(e.id) and not local(e.id) and (cls == "" or lower.declaring(cls, "fields", e.id) == "")
		if e.k != "attr" or not NAMES.has(e.name):
			return false
		return not _classes_of(whose(e.obj)).any(func(c: String) -> bool: return c != "" and lower.declaring(c, "fields", e.name) != "")

	static func _named(e: Dictionary) -> String:
		return e.id if e.k == "name" else e.name

	func _keys(e: Dictionary) -> Array:
		return [cls] if e.k == "name" and cls != "" else whose(e.obj) if e.k == "attr" else ["@Node"]

	func _at(e: Dictionary) -> String:
		return text(e.obj if e.k == "attr" else null)

	# -- What an expression's value is for

	func _join(a: Dictionary, b: Dictionary) -> Dictionary:
		if a.raw or b.raw or a.deg != null and b.deg != null and a.deg != b.deg or a.clamp != "" and b.clamp != "" and a.clamp != b.clamp:
			return RAW
		return {"raw": false, "deg": a.deg if a.deg != null else b.deg, "to": _both(a.to, b.to), "place": "", "clamp": a.clamp if a.clamp != "" else b.clamp}

	func _mark(e: Dictionary, part: String, use: Dictionary, whole := false) -> void:
		var name := _named(e)
		var at := _at(e)
		var raw: bool = use.raw or use.deg != null and use.deg != NAMES[name][1]
		var mine: bool = use.clamp != "" and use.clamp == "%s.%s" % [at, part if part != "" else "a"]
		if use.clamp != "" and not mine:
			raw = true
		if last:
			e["angle"] = {"keys": _keys(e), "part": part, "raw": raw, "clamped": mine and not raw, "to": use.to, "after": at != "" and fresh.has(at),
				"whole": whole and not raw, "copy": null, "asks": true}

	func expr(e, use: Dictionary) -> void:
		if not e is Dictionary or e.is_empty():
			return
		match e.k:
			"num", "str", "bool", "null", "scene_node", "data_raw":
				return
			"paren":
				expr(e.e, use)
			"await":
				expr(e.e, RAW)
				_runs = true
			"name":
				if local(e.id):
					asked[e.id] = _join(asked.get(e.id, NONE), use)
					if copies.has(e.id):
						copies[e.id].lines.append({"parts": PARTS, "raw": use.raw, "clamped": false, "to": use.to, "after": false, "asks": not use.get("whole", false)})
				elif is_angles(e):
					_mark(e, "", use, use.get("whole", false))
				elif lower.has_function(e.id):
					angles._loose[e.id] = true
			"attr":
				var of := bare(e.obj)
				if e.name in PARTS and is_angles(of):
					_mark(of, e.name, use)
					if of.k == "attr":
						expr(of.obj, RAW)
				elif e.name in PARTS and of.k == "name" and copies.has(of.id):
					copies[of.id].lines.append(_part_line(copies[of.id], e.name, use))
				elif is_angles(e):
					_mark(e, "", use, use.get("whole", false))
					expr(e.obj, RAW)
				else:
					expr(e.obj, RAW)
			"unary":
				expr(e.e, _part_of(use) if e.op in ["-", "+"] else RAW)
			"binary":
				var its := _part_of(use) if e.op in ["+", "-"] or use.clamp != "" and e.op in ["*", "/"] else RAW
				expr(e.l, its)
				if not e.op in ["as", "is"]:
					expr(e.r, its)
			"ternary":
				expr(e.cond, RAW)
				expr(e.a, use)
				expr(e.b, use)
			"call":
				_call(e, use)
			"lambda":
				for t: Dictionary in e.get("toks", []):
					if t.k == "ident" and defs.has(t.text):
						asked[t.text] = RAW
				if e.has("value"):
					expr(e.value, RAW)
				elif e.has("body"):
					var had := fresh
					fresh = {}
					block(e.body)
					fresh = had
			_:
				for part in e:
					if e[part] is Dictionary:
						expr(e[part], RAW)
					elif e[part] is Array:
						for item in e[part]:
							if item is Dictionary:
								expr(item, RAW)
							elif item is Array:
								for each in item:
									expr(each, RAW)

	# ...of a part of it: what it's set to isn't that part alone any more
	static func _part_of(use: Dictionary) -> Dictionary:
		return use if use.raw or use.place == "" and not use.has("whole") else {"raw": false, "deg": use.deg, "to": use.to, "place": "", "clamp": use.clamp}

	func _part_line(copy: Dictionary, part: String, use: Dictionary) -> Dictionary:
		var mine: bool = use.clamp != "" and use.clamp == "%s.%s" % [copy.at, part]
		var raw: bool = use.raw or use.deg != null and use.deg != copy.deg or use.clamp != "" and not mine
		return {"parts": [part], "raw": raw, "clamped": mine and not raw, "to": use.to, "after": false, "asks": true}

	func _call(e: Dictionary, use: Dictionary) -> void:
		var on = e.callee.obj if e.callee.k == "attr" else null
		var name: String = _named(e.callee) if e.callee.k in ["name", "attr"] else ""
		var a: Array = e.args
		var rest := 0   # the arguments from here on are looked at as any
		var static_of: String = on.id if on != null and on.k == "name" and not local(on.id) else ""
		if on == null:
			match name:
				"sin", "cos", "tan":
					expr(a[0] if not a.is_empty() else null, TURNS)
					rest = 1
				"angle_difference":
					rest = _turned(a, 2)
				"lerp_angle", "rotate_toward":
					if a.size() == 3:
						expr(a[0], RAW if use.raw or use.deg == true else _part_of(use).merged({"deg": false}, true))
						expr(a[1], TURNS)
						rest = 2
				"deg_to_rad", "rad_to_deg":
					var to_deg: bool = name == "deg_to_rad"
					if a.size() == 1 and not use.raw and use.deg in [null, not to_deg]:
						expr(a[0], use.merged({"deg": to_deg}, true))
						rest = 1
				"float":
					if a.size() == 1:
						expr(a[0], use)
						rest = 1
				"clamp", "clampf":
					if a.size() == 3 and use.place != "" and within(e, use.place.get_slice(".", use.place.get_slice_count(".") - 1), use.deg == true):
						expr(a[0], {"raw": false, "deg": use.deg, "to": use.to, "place": "", "clamp": use.place})
						rest = 1
				"wrap", "wrapf":
					if a.size() == 3 and not use.raw and _is_round(a[1], a[2], use.deg):
						expr(a[0], _part_of(use))
						rest = 1
				"Basis", "Quaternion", "Transform2D":
					var angle := 0 if name == "Transform2D" else 1
					if a.size() == 2:
						expr(a[angle], TURNS)
						expr(a[1 - angle], RAW)
						rest = 2
		elif static_of in ["Basis", "Quaternion"] and name == "from_euler":
			expr(a[0] if not a.is_empty() else null, TURNS.merged({"whole": true}))
			rest = 1
		elif static_of == "Vector2" and name == "from_angle":
			rest = _turned(a, 1)
		elif name == "rotated" and not a.is_empty():
			for i in a.size() - 1:
				expr(a[i], RAW)
			expr(a[-1], TURNS)
			rest = a.size()
		if rest == 0 and name in ["rotate_x", "rotate_y", "rotate_z", "rotate", "rotate_object_local"] and not lower.has_function(name):
			for i in a.size() - 1:
				expr(a[i], RAW)
			if not a.is_empty():
				expr(a[-1], TURNS.merged({"to": whose(on) if on != null else [cls]}, true))
			rest = a.size()
		if on != null:
			expr(on, RAW)
			if name in ADDS and not a.is_empty():
				_field_given(on, _added(e))
			if last and (name in LETS or name in LETS_3D or name == "reparent"):
				e["angle"] = {"keys": whose(on)}
		var game: bool = lower.has_function(name)
		if game:
			_handed(name, a)
		for i in range(rest, a.size()):
			expr(a[i], _param_use(name, i) if game else RAW)
		_runs = _runs or e.callee.k in ["name", "attr"] and angles._may_set(lower, PurrLowerAngles._called(e.callee, name))

	func _turned(a: Array, count: int) -> int:
		for i in mini(count, a.size()):
			expr(a[i], TURNS)
		return count

	# The nodes a call hands to a function of the game's
	func _handed(name: String, a: Array) -> void:
		var nodes: Dictionary = angles._of_names(lower).nodes
		if not nodes.has(name):
			var types := []   # of each parameter, those a node may be handed as
			for of: Array in lower.functions_named(name):
				for i in of[1].params.size():
					if i == types.size():
						types.append([])
					if not of[1].params[i].type in types[i] and type_key(of[1].params[i].type) != "":
						types[i].append(of[1].params[i].type)
			nodes[name] = types
		for i in mini(a.size(), nodes[name].size()):
			for type: String in nodes[name][i]:
				var its: Dictionary = angles.given.get_or_add("%s()%d" % [name, i], {"from": {}, "type": type_key(type)})
				for key: String in _narrow(whose(a[i]), type):
					its.from[key] = true

	# What the functions of a name do with an angle handed to them
	func _param_use(name: String, i: int) -> Dictionary:
		var uses: Dictionary = angles._of_names(lower).uses
		var key := "%s()%d" % [name, i]
		if angles._open.has(key) or angles._open.size() == DEEPEST:   # (what's still being worked out counts as read raw, and with it all of its name)
			return RAW
		var all: Dictionary = uses.get(key, NONE)
		if is_same(all, NONE):
			for of: Array in lower.functions_named(name):
				if i < of[1].params.size():
					all = _join(all, angles._used_as(lower, of[0], of[1], i))
			if is_same(all, NONE):
				all = RAW
			uses[key] = all
		return all if is_same(all, RAW) else _join(NONE, all)   # (its own, as a line keeps it)

	# -- Numbers

	# Whether a value stays where how a node is turned says the same angle
	func within(e: Dictionary, part: String, deg: bool) -> bool:
		var at := span(e)
		var most: float = rad_to_deg(WITHIN[part]) if deg else WITHIN[part]
		return at[0] >= -most and at[1] <= most

	func span(e, seen := 0) -> Array:
		var any := [-INF, INF]
		if not e is Dictionary or seen > 20:
			return any
		match e.k:
			"num":
				return [e.text.to_float(), e.text.to_float()] if not e.text.begins_with("0x") and not e.text.begins_with("0b") else any
			"paren":
				return span(e.e, seen + 1)
			"unary":
				var a := span(e.e, seen + 1)
				return [-a[1], -a[0]] if e.op == "-" else a if e.op == "+" else any
			"ternary":
				var a := span(e.a, seen + 1)
				var b := span(e.b, seen + 1)
				return [minf(a[0], b[0]), maxf(a[1], b[1])]
			"binary":
				var a := span(e.l, seen + 1)
				var b := span(e.r, seen + 1)
				if is_inf(a[0]) or is_inf(a[1]) or is_inf(b[0]) or is_inf(b[1]):
					return any
				match e.op:
					"+":
						return [a[0] + b[0], a[1] + b[1]]
					"-":
						return [a[0] - b[1], a[1] - b[0]]
					"*":
						var all := [a[0] * b[0], a[0] * b[1], a[1] * b[0], a[1] * b[1]]
						return [all.min(), all.max()]
					"/":
						return [minf(a[0] / b[0], a[1] / b[0]), maxf(a[0] / b[0], a[1] / b[0])] if b[0] == b[1] and b[0] != 0.0 else any
			"name":
				if e.id in ["PI", "TAU"]:
					return [PI, PI] if e.id == "PI" else [TAU, TAU]
				var owner: String = lower.declaring(cls, "consts", e.id) if cls != "" and not local(e.id) else ""
				if owner != "":
					return span(lower._classes[owner].consts[e.id].value, seen + 1)
			"call":
				if e.callee.k != "name" or e.args.is_empty():
					return any
				var a := span(e.args[0], seen + 1)
				match e.callee.id:
					"deg_to_rad", "rad_to_deg":
						var by := PI / 180.0 if e.callee.id == "deg_to_rad" else 180.0 / PI
						return [a[0] * by, a[1] * by]
					"float":
						return a
					"sin", "cos":
						return [-1.0, 1.0]
					"clamp", "clampf":
						if e.args.size() == 3:
							return [span(e.args[1], seen + 1)[0], span(e.args[2], seen + 1)[1]]
					"randf_range":
						if e.args.size() == 2:
							return [a[0], span(e.args[1], seen + 1)[1]]
		return any

	func _is_round(from: Dictionary, to: Dictionary, deg) -> bool:
		var a := span(from)
		var b := span(to)
		return deg != null and a[0] == a[1] and b[0] == b[1] and is_equal_approx(b[0] - a[0], 360.0 if deg else TAU)

	# -- Statements

	func block(stmts) -> void:
		if not stmts is Array:
			return
		for s: Dictionary in stmts:
			_runs = false
			statement(s)

	func statement(s: Dictionary) -> void:
		match s.k:
			"var":
				if s.value != null:
					_kept_in(s.name, s.value)
					_done(s.value)
			"assign":
				_assign(s)
			"expr":
				expr(s.e, RAW)
				_done(s.e)
			"return":
				expr(s.value, RAW)
			"if":
				for b: Array in s.branches:
					_asked_first(b[0])
				_one_of(s.branches.map(func(b: Array) -> Array: return b[1]) + [s.else_body])
			"match":
				_asked_first(s.subject)
				for b: Dictionary in s.branches:
					_asked_first(b.guard)
				_one_of(s.branches.map(func(b: Dictionary) -> Array: return b.body) + [null])
			"while", "for", "for_place":
				while true:   # which goes round until nothing it does is new
					var before := fresh.duplicate()
					for part in ["cond", "iter", "list"]:
						_asked_first(s.get(part))
					block(s.body)
					fresh = _in_both(before, fresh)
					if fresh.size() == before.size():
						break
			"await":   # Anything may run meanwhile
				expr(s.e, RAW)
				fresh = {}
			_:
				for part in ["e", "value"]:
					_asked_first(s.get(part))

	# What a line with blocks asks before them
	func _asked_first(e: Variant) -> void:
		_runs = false
		expr(e, RAW)
		if _runs:
			fresh = {}

	# Blocks of which one runs, null for none
	func _one_of(blocks: Array) -> void:
		var before := fresh
		var after: Variant = null
		for body: Variant in blocks:
			fresh = before.duplicate()
			block(body)
			after = fresh if after == null else _in_both(after, fresh)
		fresh = after

	static func _in_both(a: Dictionary, b: Dictionary) -> Dictionary:
		var both := {}
		for name: String in a:
			if b.has(name):
				both[name] = true
		return both

	# A local given a value: a node's angles whole, or a number that's used as the local is
	func _kept_in(name: String, value: Dictionary) -> void:
		var v := bare(value)
		if is_angles(v) and not flat_of(v.obj if v.k == "attr" else null) and defs[name].size() == 1:
			var at := _at(v)
			copies[name] = {"lines": [], "back": false, "at": at, "deg": NAMES[_named(v)][1], "keys": _keys(v), "after": at != "" and fresh.has(at)}
			if last:
				v["angle"] = {"keys": _keys(v), "part": "", "raw": false, "clamped": false, "to": [], "after": copies[name].after, "whole": true,
					"copy": copies[name], "asks": false}
			if v.k == "attr":
				expr(v.obj, RAW)
			return
		expr(value, uses.get(name, NONE))

	# After a statement: whether what it called may have set angles, or had Godot work a node's out anew
	func _done(e: Dictionary) -> void:
		if _runs:
			fresh = {}
		var call := bare(e)
		if call.k != "call" or not call.callee.k in ["name", "attr"] or lower.has_function(_named(call.callee)):
			return
		var on = call.callee.obj if call.callee.k == "attr" else null
		if _named(call.callee) in ["rotate", "look_at"] and flat_of(on):
			fresh = {}   # which adds to the number it has
		elif _named(call.callee) in LETS or _named(call.callee) in LETS_3D and not flat_of(on):
			if text(on) != "":
				fresh[text(on)] = true

	func _assign(s: Dictionary) -> void:
		var t := bare(s.target)
		var part := ""
		if t.k == "attr" and t.name in PARTS:
			var of := bare(t.obj)
			if is_angles(of):
				part = t.name
				t = of
			elif of.k == "name" and copies.has(of.id):
				_set_copy(copies[of.id], t.name, s)
				return
		if is_angles(t):
			_set_angles(s, t, part)
			return
		if t.k == "name" and local(t.id):
			if s.op in ["=", "+=", "-="]:
				expr(s.value, uses.get(t.id, NONE))
			else:
				expr(s.value, RAW)
				asked[t.id] = RAW
			copies.erase(t.id)
			_done(s.value)
			return
		expr(s.value, RAW)
		for inner in ([t.obj] if t.k == "attr" else [t.obj, t.index] if t.k == "index" else []):
			expr(inner, RAW)
		_field_given(t, s.value)
		_done(s.value)
		var own: bool = t.k == "name"
		if t.k == "attr" and t.name in PARTS + ["w"]:
			t = bare(t.obj)
			own = t.k == "name"
		if t.k in ["name", "attr"] and _named(t) in LETS_SET and not flat_of(null if own else t.obj):
			if last:
				t["angle"] = {"keys": _keys(t)}
			if _at(t) != "":
				fresh[_at(t)] = true

	# The nodes a line puts in a field
	func _field_given(t: Dictionary, value: Dictionary) -> void:
		var of := _list_of(t)
		if not of.k in ["name", "attr"]:
			return
		for key: String in whose(of):
			if not _is_field(key):
				continue
			var field := _field_named(key)
			if type_key(field.type) == "":
				continue
			var its: Dictionary = angles.given.get_or_add(key, {"from": {}, "type": ""})
			for from: String in _narrow(whose(value), field.type):
				its.from[from] = true

	func _set_copy(copy: Dictionary, part: String, s: Dictionary) -> void:
		var use := {"raw": false, "deg": copy.deg, "to": copy.keys, "place": "%s.%s" % [copy.at, part], "clamp": ""}
		var plain: bool = s.op == "="
		copy.lines.append({"sets": {part: plain and within(s.value, part, copy.deg)}, "parts": [] if plain or s.op in ["+=", "-="] else [part],
			"raw": not s.op in ["=", "+=", "-="], "clamped": false, "to": [], "after": copy.after, "asks": plain or part == "x"})
		expr(s.value, use if plain else _part_of(use) if s.op in ["+=", "-="] else RAW)

	func _set_angles(s: Dictionary, t: Dictionary, part: String) -> void:
		var name := _named(t)
		var keys := _keys(t)
		var at := _at(t)
		var deg: bool = NAMES[name][1]
		var flat := flat_of(t.obj if t.k == "attr" else null)
		var adds: bool = s.op in ["+=", "-="]
		var turn := {"raw": false, "deg": deg, "to": keys, "place": "", "clamp": ""}
		var sets := {}
		var asks := false
		var parts := []
		var v := bare(s.value)
		var three: bool = v.k == "call" and v.callee.k == "name" and v.callee.id == "Vector3" and v.args.size() == 3
		var after: bool = at != "" and fresh.has(at)
		if not s.op in ["=", "+=", "-="]:
			parts = [part] if part != "" else ["a"] if flat else PARTS
			asks = true
			expr(s.value, RAW)
		if part != "" or flat:
			var one := part if part != "" else "a"
			sets[one] = s.op == "=" and within(s.value, one, deg)
			asks = asks or part != "" and (s.op == "=" or part == "x")
			if s.op == "=":
				expr(s.value, turn.merged({"place": "%s.%s" % [at, one]}, true))
			elif adds:
				expr(s.value, turn)
		elif three:
			for i in 3:
				var zero: bool = span(v.args[i]) == [0.0, 0.0]
				if s.op == "=" or not (adds and zero):
					sets[PARTS[i]] = s.op == "=" and within(v.args[i], PARTS[i], deg)
				if s.op == "=":
					expr(v.args[i], turn.merged({"place": "%s.%s" % [at, PARTS[i]]}, true))
				elif adds:
					expr(v.args[i], turn)
			asks = asks or adds and sets.has("x")
		elif s.op == "=" and v.k == "name" and copies.has(v.id) and copies[v.id].at == at and copies[v.id].deg == deg:
			copies[v.id].back = true   # the node's own, with what was set of them (the copy's lines)
		else:
			var still: bool = s.op == "=" and v.k == "attr" and v.obj.k == "name" and v.obj.id == "Vector3" and v.name in ["ZERO", "ONE", "UP", "DOWN", "LEFT", "RIGHT", "FORWARD", "BACK"]
			for one in PARTS:
				sets[one] = still
			asks = asks or adds
			if s.op == "=":
				expr(s.value, turn.merged({"whole": true}))
			elif adds:
				expr(s.value, turn)
		if t.k == "attr":
			expr(t.obj, RAW)
		if last:
			t["angle"] = {"keys": keys}
			s["angle"] = {"keys": keys, "sets": sets, "parts": parts, "raw": not parts.is_empty(), "clamped": false, "asks": asks, "after": after, "to": []}
		fresh = {}


func _used_as(lower: RefCounted, owner: String, f: Dictionary, i: int) -> Dictionary:
	var key := "%s.%s.%d" % [owner, f.name, i]
	if _params.has(key):
		return _params[key]
	_params[key] = _Walk.RAW   # one that calls itself
	if not f.body is Array:
		return _Walk.RAW
	var at := "%s()%d" % [f.name, i]
	_open[at] = _open.get(at, 0) + 1
	var walk := _Walk.new()
	walk.angles = self
	walk.lower = lower
	walk.cls = owner
	walk.flat_own = lower.put_flat(lower._classes[owner].base)
	walk.fname = f.name
	walk.define(f.params, true)
	walk.gather(f.body)
	for again in 32:
		walk.asked = {}
		walk.copies = {}
		walk.fresh = {}
		walk.block(f.body)
		if walk.asked == walk.uses:
			break
		walk.uses = walk.asked
	_params[key] = walk.uses.get(f.params[i].name, _Walk.NONE.merged({}))
	_open[at] -= 1
	if _open[at] == 0:
		_open.erase(at)
	walk.angles = null
	walk.lower = null
	return _params[key]
