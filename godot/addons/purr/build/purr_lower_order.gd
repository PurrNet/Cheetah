## What a call may change, for the order Godot works things out in: a field written alone beside a call is read after it
## (`hp + hurt()` adds the hp that `hurt` left), and everything else from left to right (PurrLowerCtx._in_turn).
@tool
class_name PurrLowerOrder
extends RefCounted

## How a name is changed: set to something else, or changed where it is (`tags.append(3)`, `tags[0] = 3`), and then which
## elements it has too (not by `bags[0].count = 3`)
const SET := 1
const EDITED := 2
const MOVED_IN := 4

# Godot's own calls that move a node, and what of it they set
const MOVERS := ["move_and_slide", "move_and_collide", "translate", "global_translate", "rotate", "rotate_x", "rotate_y",
	"rotate_z", "look_at", "apply_impulse", "apply_central_impulse", "apply_torque_impulse", "reparent"]
const MOVED := ["position", "global_position", "velocity", "linear_velocity", "angular_velocity", "rotation", "global_rotation", "quaternion"]

var lower: PurrLower
var _bodies := {}    # a function's name: every function of the game called that
var _changes := {}   # a function's name: what a call of it may change


func _init(l: PurrLower) -> void:
	lower = l


## The names of fields the calls written in `node` may change, and how. By name alone, so whichever node's it is. `aliases`:
## the places locals there are other names of
func changed_by(node, inside := "", aliases := {}) -> Dictionary:
	var out := {}
	var held := {}
	for name in aliases:
		held[name] = {}
		_mark(aliases[name], held[name], EDITED | MOVED_IN, held)
	_calls_in(node, inside, held, out)
	return out


func _calls_in(node, inside: String, held: Dictionary, out: Dictionary) -> void:
	if node is Array:
		for part in node:
			_calls_in(part, inside, held, out)
		return
	if not node is Dictionary:
		return
	if node.get("k", "") == "lambda":   # Handed to `map` and its like, which run it there
		_merge(out, changed_in(node.get("body", []), inside))
	if node.get("k", "") == "call":
		_call(node, inside, held, out)
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_calls_in(node[key], inside, held, out)


# What one call may change: what its function does, and what it is called on or handed
func _call(e: Dictionary, inside: String, held: Dictionary, out: Dictionary) -> void:
	var c: Dictionary = e.callee
	var fn := called(e)
	if fn == "super":
		fn = inside
	if fn in MOVERS:
		for name in MOVED:
			out[name] = SET
	if c.k == "attr" and fn in PurrLower.MUTATING_METHODS:
		_mark(c.obj, out, EDITED | MOVED_IN, held)
	if lower.has_function(fn):
		_merge(out, of(fn))
		var taken: Dictionary = lower.written_by_name(fn)
		for i in taken:
			if i < e.args.size():
				_mark(e.args[i], out, EDITED | MOVED_IN, held)


static func called(e: Dictionary) -> String:
	return e.callee.id if e.callee.k == "name" else e.callee.name if e.callee.k == "attr" else ""


## What a call of any function named `fn` may change, and what those it calls may
func of(fn: String) -> Dictionary:
	if _changes.has(fn):
		return _changes[fn]
	var out := {}
	var seen := {}
	var ask := [fn]
	while not ask.is_empty():
		var name: String = ask.pop_back()
		if seen.has(name):
			continue
		seen[name] = true
		for f in _bodies_of(name):
			var held := {}   # its own locals: the places each was given, as an array there is the same one
			for p in f.params:
				held[p.name] = {}
			_in_body(f.body, name, held, out, ask)
	_changes[fn] = out
	return out


func _bodies_of(fn: String) -> Array:
	if _bodies.is_empty():
		for owner in lower._classes.values() + lower._systems.values() + lower._inputs.values():
			for f in owner.funcs:
				if not _bodies.has(f.name):
					_bodies[f.name] = []
				_bodies[f.name].append(f)
	return _bodies.get(fn, [])


## Whether `f` sets the field `name` to another array before it changes what it holds
func sets_first(f: Dictionary, name: String) -> bool:
	for s in f.body:
		if s.k == "assign" and s.op == "=" and own_name(s.target) == name:
			return true
		if changed_in([s], f.name).get(name, 0) & EDITED != 0:
			return false
	return false


func _in_body(node, inside: String, held: Dictionary, out: Dictionary, ask: Array) -> void:
	if node is Array:
		for part in node:
			_in_body(part, inside, held, out, ask)
		return
	if not node is Dictionary or node.get("k", "") == "lambda":
		return
	match node.get("k", ""):
		"var", "for":
			var names := {}
			var from = node.value if node.k == "var" else node.iter
			if from != null:
				_mark(from, names, EDITED | MOVED_IN if node.k == "var" else EDITED, held)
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
					_mark(root.obj, out, EDITED, held)
				elif node.op == "=" and held.has(name):
					var more: Dictionary = held[name].duplicate()
					_mark(node.value, more, EDITED | MOVED_IN, held)
					held[name] = more
			else:
				_mark(root.obj if root.k in ["index", "data_get"] else root, out, EDITED | MOVED_IN, held)
		"call":
			var c: Dictionary = node.callee
			var fn := called(node)
			ask.append(inside if fn == "super" else fn)
			if fn in MOVERS:
				for name in MOVED:
					out[name] = SET
			if c.k == "attr" and fn in PurrLower.MUTATING_METHODS:
				_mark(c.obj, out, EDITED | MOVED_IN, held)
			var taken: Dictionary = lower.written_by_name(fn)
			for i in taken:
				if i < node.args.size():
					_mark(node.args[i], out, EDITED | MOVED_IN, held)
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_in_body(node[key], inside, held, out, ask)


# Every name along a place, as changed where it is: the last by `how`, and the others hold it as they did. `held`: what each
# local is another name of
func _mark(e: Dictionary, out: Dictionary, how: int, held: Dictionary) -> void:
	while e.k in ["attr", "index", "paren", "data_get", "data_some"]:
		if e.k == "attr":
			out[e.name] = out.get(e.name, 0) | how
		if not e.k in ["paren", "data_some"]:
			how = EDITED
		e = e.e if e.k in ["paren", "data_some"] else e.obj
	match e.k:
		"name":
			if held.has(e.id) and not e.has("own"):
				for name in held[e.id]:
					out[name] = out.get(name, 0) | held[e.id][name] & how
			else:
				out[e.id] = out.get(e.id, 0) | how
		"ternary":
			_mark(e.a, out, how, held)
			_mark(e.b, out, how, held)
		"call":   # ...and the array it returns is one a field holds, or one it was handed
			for name in gives(called(e)):
				if not name is int:
					out[name] = out.get(name, 0) | how
				elif name < e.args.size():
					_mark(e.args[name], out, how, held)


## Whether the list at `e` may have other elements after `changes`, or they'd be in other places. `aliases`: the places locals
## are other names of
static func moved_in(e: Dictionary, changes: Dictionary, aliases: Dictionary) -> bool:
	var how := MOVED_IN
	while true:
		if e.k == "name" and aliases.has(e.id) and not e.has("own"):
			e = aliases[e.id]
		elif e.k in ["paren", "data_some"]:
			e = e.e
		elif e.k in ["index", "data_get"]:   # (a list in a list: any change to that may be to this one)
			e = e.obj
			how = EDITED
		else:
			break
	return not e.k in ["name", "attr"] or changes.get(e.id if e.k == "name" else e.name, 0) & how != 0


static func _merge(out: Dictionary, more: Dictionary) -> void:
	for name in more:
		out[name] = out.get(name, 0) | more[name]


static func _plain(e: Dictionary) -> Dictionary:
	while e.k == "paren":
		e = e.e
	return e


## The fields on the way to what a call of `fn` gives back, where that's all it does: `func hand() -> Array[int]: return _hand`.
## null where a function named so does more
func only_gives(fn: String) -> Variant:
	var out := []
	for f in _bodies_of(fn):
		if not f.read or f.body.size() != 1 or f.body[0].k != "return" or f.body[0].value == null:
			return null
		var e := _plain(f.body[0].value)
		while e.k == "attr":
			out.append(e.name)
			e = _plain(e.obj)
		if e.k != "name":
			return null
		if e.id != "self" and not f.params.any(func(p: Dictionary) -> bool: return p.name == e.id):
			out.append(e.id)
	return out if _bodies.has(fn) else null


## `hp` or `self.hp`: the name, "" for anything else
static func own_name(e: Dictionary) -> String:
	e = _plain(e)
	if e.k == "name":
		return e.id
	return e.name if e.k == "attr" and _plain(e.obj).k == "name" and _plain(e.obj).id == "self" else ""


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


# ---------------------------------------------------------------------------
# Arrays and dictionaries, which two names can hold as one (PurrLowerAliases)

## What an array a value is may be held by: a local's name or a field's
const LOCAL := 1
const FIELD := 2

var _gives := {}     # a function's name: the fields whose arrays it may return, and the numbers of the parameters
var _stores := {}    # a function's name: the parameters it keeps in a field, by number: those fields
var _edited := {}    # every name whose array is changed where it is, in any function
var _asked := {}


## What the statements `nodes`, and the functions they call, change
func changed_in(nodes: Array, inside: String) -> Dictionary:
	var out := {}
	var ask := []
	var held := {}
	_in_body(nodes, inside, held, out, ask)
	for fn in ask:
		_merge(out, of(fn))
	return out


## Whether any function changes the array of a field named so where it is
func edited(name: String) -> bool:
	if _edited.is_empty():
		_edited[""] = EDITED
		of("")
		for fn in _bodies:
			_merge(_edited, of(fn))
	return _edited.get(name, 0) & EDITED != 0


## The names that hold the array or dictionary a value is: `tags` of `tags`, `a` and `b` of `a if x else b`, and those
## whose array a function returns. `held`: what the function's own locals hold
func sources(e, held := {}, inside := "") -> Dictionary:
	if e == null:
		return {}
	match e.k:
		"paren":
			return sources(e.e, held, inside)
		"ternary":
			return sources(e.a, held, inside).merged(sources(e.b, held, inside))
		"binary":
			return sources(e.l, held, inside) if e.op == "as" else {}
		"name":
			return held[e.id] if held.has(e.id) else {} if e.id == "self" else {e.id: LOCAL}
		"attr":
			return {e.name: FIELD}
		"index", "data_some":
			return sources(e.obj if e.k == "index" else e.e, held, inside)
		"call":
			var fn := called(e)
			var out := {}
			for name in gives(inside if fn == "super" else fn):
				if name is int:
					if name < e.args.size():
						out.merge(sources(e.args[name], held, inside))
				else:
					out[name] = FIELD
			return out
	return {}


## The fields whose arrays a call of `fn` may return, and by number the parameters it may give back
func gives(fn: String) -> Dictionary:
	_look(fn)
	return _gives.get(fn, {})


## The parameters `fn` keeps in a field, by number, and those fields
func stores(fn: String) -> Dictionary:
	_look(fn)
	return _stores.get(fn, {})


func _look(fn: String) -> void:
	if _asked.has(fn) or not lower.has_function(fn):
		return
	_asked[fn] = true
	_gives[fn] = {}
	_stores[fn] = {}
	for f in _bodies_of(fn):
		if not f.read:
			continue
		var held := {}
		for i in f.params.size():
			held[f.params[i].name] = {i: LOCAL} if f.params[i].type == "" or PurrLower.by_reference(f.params[i].type) else {}
		var returns: bool = f.ret == "" or PurrLower.by_reference(f.ret)
		_look_in(f.body, fn, held, returns)


func _look_in(node, fn: String, held: Dictionary, returns: bool) -> void:
	if node is Array:
		for part in node:
			_look_in(part, fn, held, returns)
		return
	if not node is Dictionary or node.get("k", "") == "lambda":
		return
	match node.get("k", ""):
		"var":
			held[node.name] = sources(node.value, held, fn)
		"for":
			held[node.name] = {}
		"return":
			if returns and node.value != null:
				_gives[fn].merge(sources(node.value, held, fn))
		"assign":
			var into := own_name(node.target)
			if into == "" and _plain(node.target).k == "attr":
				into = _plain(node.target).name
			if node.op == "=" and into != "":
				if _plain(node.target).k == "name" and held.has(into):
					held[into] = held[into].merged(sources(node.value, held, fn))
				else:
					for name in sources(node.value, held, fn):
						if name is int:
							_stores[fn][name] = _stores[fn].get(name, {}).merged({into: true})
		"call":
			var other := called(node)
			if lower.has_function(other):
				var kept := stores(other)
				for i in kept:
					if i < node.args.size():
						for name in sources(node.args[i], held, fn):
							if name is int:
								_stores[fn][name] = _stores[fn].get(name, {}).merged(kept[i])
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_look_in(node[key], fn, held, returns)
