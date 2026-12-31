## What a call may change, for the order Godot works things out in: a field written alone beside a call is read after it
## (`hp + hurt()` adds the hp that `hurt` left), and everything else from left to right (PurrLowerCtx._in_turn).
@tool
class_name PurrLowerOrder
extends RefCounted

## How a name is changed: set to something else, or changed where it is (`tags.append(3)`, `tags[0] = 3`)
const SET := 1
const EDITED := 2
## Beside EDITED, where an array or a dictionary may hold others after: `slots` by `slots.pop_back()`, not by `slots[0].take()`
const REFILLED := 4

# Godot's own calls that move a node, and what of it they set
const MOVERS := ["move_and_slide", "move_and_collide", "translate", "global_translate", "rotate", "rotate_x", "rotate_y",
	"rotate_z", "rotate_object_local", "translate_object_local", "look_at", "apply_impulse", "apply_central_impulse", "apply_torque_impulse", "reparent"]
const MOVED := ["position", "rotation", "velocity", "linear_velocity", "angular_velocity"]

# Godot's names for one place, one turn and one size: what sets one of them sets what the others read
const ONE := [["position", "global_position", "transform", "global_transform"],
	["rotation", "rotation_degrees", "global_rotation", "global_rotation_degrees", "quaternion", "basis", "global_basis", "transform", "global_transform"],
	["scale", "global_scale", "basis", "global_basis", "transform", "global_transform"]]

var lower: PurrLower
var _bodies := {}    # a function's name: every function of the game called that
var _changes := {}   # a function's name: what a call of it may change


func _init(l: PurrLower) -> void:
	lower = l


## The names of fields the calls written in `node` may change, and how. By name alone, so whichever node's it is
func changed_by(node, inside := "") -> Dictionary:
	var out := {}
	_calls_in(node, inside, out)
	return _by_all_names(out)


# ...and a node's place, turn and size by each of their names
static func _by_all_names(out: Dictionary) -> Dictionary:
	for names in ONE.filter(func(those: Array) -> bool: return those.any(func(n: String) -> bool: return out.has(n))):
		for name in names:
			out[name] = out.get(name, 0) | SET
	return out


func _calls_in(node, inside: String, out: Dictionary) -> void:
	if node is Array:
		for part in node:
			_calls_in(part, inside, out)
		return
	if not node is Dictionary:
		return
	if node.get("k", "") == "lambda":   # Handed to `map` and its like, which run it there
		_merge(out, changed_in(node.get("body", []), inside))
	if node.get("k", "") == "call":
		_merge(out, _call(node, inside))
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_calls_in(node[key], inside, out)


# What one call may change: what its function does, and what it is called on or handed
func _call(e: Dictionary, inside: String) -> Dictionary:
	var out := {}
	var c: Dictionary = e.callee
	var fn: String = c.id if c.k == "name" else (c.name if c.k == "attr" else "")
	if fn == "super":
		fn = inside
	if fn in MOVERS:
		for name in MOVED:
			out[name] = SET
	if c.k == "attr" and fn in PurrLower.MUTATING_METHODS:
		_mark(c.obj, out)
	if lower.has_function(handed_function(e)):
		_merge(out, of(handed_function(e)))
	if lower.has_function(fn):
		_merge(out, of(fn))
		var taken: Dictionary = lower.written_by_name(fn)
		for i in taken:
			if i < e.args.size():
				_mark(e.args[i], out)
	return out


## The function that `map` and its like are handed by its name, which they run there: "" for none
static func handed_function(e: Dictionary) -> String:
	return own_name(e.args[0]) if e.callee.k == "attr" and PurrLowerLists.TAKES_FUNCTION.has(e.callee.name) and not e.args.is_empty() else ""


## What a call of any function named `fn` may change, and what those it calls may
func of(fn: String) -> Dictionary:
	if _changes.has(fn):
		return _changes[fn]
	if _bodies.is_empty():
		for owner in lower._classes.values() + lower._systems.values() + lower._inputs.values():
			for f in owner.funcs:
				if not _bodies.has(f.name):
					_bodies[f.name] = []
				_bodies[f.name].append(f)
	var out := {}
	var seen := {}
	var ask := [fn]
	while not ask.is_empty():
		var name: String = ask.pop_back()
		if seen.has(name):
			continue
		seen[name] = true
		for f in _bodies.get(name, []):
			var held := {}   # its own locals: the places each was given, as an array there is the same one
			for p in f.params:
				held[p.name] = {}
			_in_body(f.body, name, held, out, ask)
	_changes[fn] = out
	return out


func _in_body(node, inside: String, held: Dictionary, out: Dictionary, ask: Array) -> void:
	if node is Array:
		for part in node:
			_in_body(part, inside, held, out, ask)
		return
	if not node is Dictionary:
		return
	match node.get("k", ""):
		"var", "for":
			var names := {}
			var from = node.value if node.k == "var" else node.iter
			if from != null:
				_mark(from, names)
			held[node.name] = names
		"assign":
			var root := _plain(node.target)
			if root.k in ["name", "attr"]:
				var name := own_name(root)
				if name == "" and root.k == "attr":
					out[root.name] = out.get(root.name, 0) | SET
				elif name != "" and (root.k == "attr" or not held.has(name)):
					out[name] = out.get(name, 0) | SET
				if root.k == "attr":
					_mark_held(root.obj, held, out)
				elif node.op == "=" and held.has(name):
					var more := {}
					_mark(node.value, more)
					held[name] = held[name].merged(more)
			else:
				_mark_held(root.obj if root.k in ["index", "data_get"] else root, held, out)
		"call":
			var c: Dictionary = node.callee
			var fn: String = c.id if c.k == "name" else (c.name if c.k == "attr" else "")
			ask.append(inside if fn == "super" else fn)
			ask.append(handed_function(node))
			if c.k == "attr" and PurrLowerLists.TAKES_FUNCTION.has(fn):   # (it runs what it's handed there: a lambda's is one `return`)
				for a in node.args:
					if a.k == "lambda" and a.has("value"):
						var given := {}
						for p in a.params:
							given[p.name] = {}
						_in_body(a.value, inside, held.merged(given, true), out, ask)
			if fn in MOVERS:
				for name in MOVED:
					out[name] = SET
			if c.k == "attr" and fn in PurrLower.MUTATING_METHODS:
				_mark_held(c.obj, held, out)
			var taken: Dictionary = lower.written_by_name(fn)
			for i in taken:
				if i < node.args.size():
					_mark_held(node.args[i], held, out)
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_in_body(node[key], inside, held, out, ask)


func _mark_held(e: Dictionary, held: Dictionary, out: Dictionary) -> void:
	var base := e
	while base.k in ["attr", "index", "paren", "data_get", "data_some"]:
		if base.k == "attr" and own_name(base) != "":
			break
		base = base.e if base.k in ["paren", "data_some"] else base.obj
	if base.k == "name" and held.has(base.id):
		_merge(out, held[base.id])
		if e != base:
			var names := {}
			_mark(e, names)
			names.erase(base.id)
			_merge(out, names)
		return
	_mark(e, out)


# Every name along a place, as changed where it is. Only the place itself may hold others after, not what it's found through
static func _mark(e: Dictionary, out: Dictionary) -> void:
	var how := EDITED | REFILLED
	while e.k in ["attr", "index", "paren", "name", "data_get", "data_some"]:
		if e.k == "name":
			out[e.id] = out.get(e.id, 0) | how
			return
		if e.k == "attr":
			out[e.name] = out.get(e.name, 0) | how
		if not e.k in ["paren", "data_some"]:
			how = EDITED
		e = e.e if e.k in ["paren", "data_some"] else e.obj


static func _merge(out: Dictionary, more: Dictionary) -> void:
	for name in more:
		out[name] = out.get(name, 0) | more[name]


static func _plain(e: Dictionary) -> Dictionary:
	while e.k in ["paren", "number"]:   # (a value kept as a number: PurrLowerCtx._numbers_in)
		e = e.e
	return e


## `hp` or `self.hp`: the name, "" for anything else
static func own_name(e: Dictionary) -> String:
	e = _plain(e)
	if e.k == "name":
		return e.id
	return e.name if e.k == "attr" and _plain(e.obj).k == "name" and _plain(e.obj).id == "self" else ""


## An expression as a script writes it, for a message: `slots[i].tags`
static func text(e: Dictionary) -> String:
	match e.k:
		"name":
			return e.id
		"attr":
			return "%s.%s" % [text(e.obj), e.name]
		"index", "data_get":
			return "%s[%s]" % [text(e.obj), text(e.index)]
		"num":
			return e.text
		"str":
			return "\"%s\"" % e.text
		"paren", "data_some":
			return "(%s)" % text(e.e) if e.k == "paren" else text(e.e)
		"unary":
			return e.op + text(e.e)
		"binary":
			return "%s %s %s" % [text(e.l), e.op, text(e.r)]
		"call":
			return "%s(%s)" % [text(e.callee), ", ".join(e.args.map(func(a: Dictionary) -> String: return text(a)))]
	return "..."


## What the statements `nodes`, and the functions they call, change
func changed_in(nodes: Array, inside: String) -> Dictionary:
	var out := {}
	var ask := []
	var held := {}
	_in_body(nodes, inside, held, out, ask)
	for fn in ask:
		_merge(out, of(fn))
	return out


## The names a place is found by: `tags` and `at` of `tags[at].count`
static func names_in(node, out := {}) -> Dictionary:
	if node is Array:
		for part in node:
			names_in(part, out)
	elif node is Dictionary:
		if node.get("k", "") == "name":
			out[node.id] = true
		elif node.get("k", "") == "attr":
			out[node.name] = true
		for key in node:
			if node[key] is Array or node[key] is Dictionary:
				names_in(node[key], out)
	return out


## What `node` reads, by name: what it names, and for a property what its getter reads, which Godot runs right there
func read_in(node) -> Dictionary:
	var out := names_in(node)
	var ask := out.keys()
	while not ask.is_empty():
		var getter: String = PurrGDParser.GETTER % ask.pop_back()
		if not lower.has_function(getter):
			continue
		of("")   # (_bodies)
		for fn in _run_by([getter]):
			for f in _bodies[fn]:
				for name in names_in(f.body):
					if not out.has(name):
						out[name] = true
						ask.append(name)
	return out


# Those of the functions named in `ask`, and of what they call
func _run_by(ask: Array) -> Dictionary:
	var out := {}
	while not ask.is_empty():
		var fn: String = ask.pop_back()
		if not out.has(fn) and _bodies.has(fn):
			out[fn] = true
			for f in _bodies[fn]:
				_in_body(f.body, fn, {}, {}, ask)
	return out
