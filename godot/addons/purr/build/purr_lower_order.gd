## What a call may change, for the order Godot works things out in: a field written alone beside a call is read after it
## (`hp + hurt()` adds the hp that `hurt` left), and everything else from left to right (PurrLowerCtx._in_turn). A field is
## known by its name, whichever node's it is. An array or a dictionary has as many names as a script gives it, so one that's
## changed is known by its type too, "@Array[int]": it may be any other of that type.
@tool
class_name PurrLowerOrder
extends RefCounted

## How a name is changed: set to something else, or changed where it is (`tags.append(3)`, `tags[0] = 3`)
const SET := 1
const EDITED := 2
## Beside EDITED, where an array or a dictionary may hold others after: `slots` by `slots.pop_back()`, not by `slots[0].take()`
const REFILLED := 4

# What a property's getter is called, but for the property's own name
const GET := ["get_", "__value"]

# Godot's own calls that move a node, and what of it they set
const MOVERS := ["move_and_slide", "move_and_collide", "translate", "global_translate", "rotate", "rotate_x", "rotate_y",
	"rotate_z", "rotate_object_local", "translate_object_local", "look_at", "apply_impulse", "apply_central_impulse", "apply_torque_impulse", "reparent"]
const MOVED := ["position", "rotation", "velocity", "linear_velocity", "angular_velocity"]

# Godot's names for one place, one turn and one size: what sets one of them sets what the others read
const ONE := [["position", "global_position", "transform", "global_transform"],
	["rotation", "rotation_degrees", "global_rotation", "global_rotation_degrees", "quaternion", "basis", "global_basis", "transform", "global_transform"],
	["scale", "global_scale", "basis", "global_basis", "transform", "global_transform"]]

var lower: PurrLower
var _bodies := {}    # a function's name: every function of the game called that, each with who has it
var _fields := {}    # a field's name: the arrays and dictionaries that those called that may be (kinds)
var _getters := {}   # a property's name: its getter
var _does := {}      # a function's name: what those called that do themselves: {changes, calls, gives}
var _changes := {}   # a function's name: what a call of it may change
var _makes_all := {} # a function's name: whether every array it gives is one it made (_makes)


func _init(l: PurrLower) -> void:
	lower = l


## What the calls written in `node` may change, and how: the names of fields, and the types of arrays and dictionaries.
## `locals` are those of the function it's written in, by type
func changed_by(node, inside := "", locals := {}) -> Dictionary:
	var out := {}
	_calls_in(node, inside, locals, out)
	return _by_all_names(out)


# ...and a node's place, turn and size by each of their names
static func _by_all_names(out: Dictionary) -> Dictionary:
	if out.is_empty():
		return out
	for names in ONE.filter(func(those: Array) -> bool: return those.any(func(n: String) -> bool: return out.has(n))):
		for name in names:
			out[name] = out.get(name, 0) | SET
	return out


## Whether `changes` has one of what `reads` names: a field, or an array that may be the one that's changed
static func touches(changes: Dictionary, reads: Dictionary, how := SET | EDITED | REFILLED) -> bool:
	for name: String in reads:
		if changes.get(name, 0) & how or name.begins_with("@") and changes.get("@", 0) & how:
			return true
	return reads.has("@") and changes.keys().any(func(n: String) -> bool: return n.begins_with("@") and changes[n] & how)


func _calls_in(node, inside: String, locals: Dictionary, out: Dictionary) -> void:
	if node is Array:
		for part in node:
			_calls_in(part, inside, locals, out)
		return
	if not node is Dictionary:
		return
	if node.get("k", "") == "lambda":   # Handed to `map` and its like, which run it there
		_merge(out, changed_in(node.get("body", []), inside, locals))
	if node.get("k", "") == "call":
		_merge(out, _call(node, inside, locals))
	elif node.get("k", "") in ["name", "attr"] and not (node.k == "name" and locals.has(node.id)):
		_merge(out, _by_getter(node.get("id", node.get("name", ""))))
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_calls_in(node[key], inside, locals, out)


# What reading a property may change
func _by_getter(name: String) -> Dictionary:
	_look()
	return of(_getters[name]) if _getters.has(name) else {}


## Whether reading `e` changes something, as the getter of a property may
func writes(e: Dictionary) -> bool:
	return not _by_getter(e.get("id", e.get("name", ""))).is_empty()


# What one call may change: what its function does, and what it is called on or handed
func _call(e: Dictionary, inside: String, locals: Dictionary) -> Dictionary:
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
		_mark_kinds(c.obj, locals, out)
	if lower.has_function(handed_function(e)):
		_merge(out, of(handed_function(e)))
	if lower.has_function(fn):
		_merge(out, of(fn))
		var taken: Dictionary = lower.written_by_name(fn)
		for i in taken:
			if i < e.args.size():
				_mark(e.args[i], out)
				_mark_kinds(e.args[i], locals, out)
	return out


## The function that `map` and its like are handed by its name, which they run there: "" for none
static func handed_function(e: Dictionary) -> String:
	return own_name(e.args[0]) if e.callee.k == "attr" and PurrLowerLists.TAKES_FUNCTION.has(e.callee.name) and not e.args.is_empty() else ""


# The game's functions and fields, by their names
func _look() -> void:
	if not _bodies.is_empty():
		return
	for owner in lower._classes.values() + lower._systems.values() + lower._inputs.values():
		for f in owner.funcs:
			if not _bodies.has(f.name):
				_bodies[f.name] = []
			_bodies[f.name].append([owner.name, f])
			if f.name.begins_with(GET[0]) and f.name.ends_with(GET[1]):
				_getters[f.name.trim_prefix(GET[0]).trim_suffix(GET[1])] = f.name
		for what: String in ["fields", "statics"]:
			for name in owner.get(what, {}):
				_field(name, lower._ctx_type(owner[what][name].type, owner.name))
	for type in lower.shared_types:
		for name in lower.shared_types[type].fields:
			_field(name, lower.shared_types[type].fields[name])


func _field(name: String, type: String) -> void:
	_fields[name] = _fields.get(name, {}).merged(kind(type))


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
		var its := _done_by(name)
		_merge(out, its.changes)
		ask.append_array(its.calls)
	_changes[fn] = out
	return out


# What the functions named `fn` do themselves: `changes`, the `calls` they make, and what they give, as _held names it
func _done_by(fn: String) -> Dictionary:
	_look()
	if not _does.has(fn):
		var its := {"changes": {}, "calls": [], "gives": []}
		_does[fn] = its
		_makes_all[fn] = false   # (asked before it's known: it may give what it's given)
		for body: Array in _bodies.get(fn, []):
			var f: Dictionary = body[1]
			var own := {"cls": body[0], "held": {}, "kinds": {}, "params": {}}
			for p in f.params:
				own.held[p.name] = {}
				own.kinds[p.name] = kind(lower._ctx_type(p.get("of", p.type), body[0]))
				own.params[p.name] = true
			_body(f.body, fn, own, its)
		_makes_all.erase(fn)
	return _does[fn]


# Its locals first, each with every array it may be: one that a line gives another name to is that one further up too, in a loop
func _body(nodes, inside: String, own: Dictionary, its: Dictionary) -> void:
	var had := -1
	for i in 4:
		_locals_in(nodes, own)
		if own.hash() == had:
			break
		had = own.hash()
	_in_body(nodes, inside, own, its)


func _locals_in(node, own: Dictionary) -> void:
	if node is Array:
		for part in node:
			_locals_in(part, own)
		return
	if not node is Dictionary:
		return
	match node.get("k", ""):
		"var":
			var type := "" if node.type == "" else lower._ctx_type(node.type.trim_suffix("?"), own.cls)
			_local(node.name, own, {} if node.value == null else _held(node.value, own), kind(type) if type != "" or node.value == null else kinds(node.value, own.kinds))
		"for":
			var names := {}
			_mark(node.iter, names)
			_local(node.name, own, names, _elements(kinds(node.iter, own.kinds)))
		"assign":
			var root := _plain(node.target)
			if root.k == "name" and node.op == "=" and own.held.has(root.id):
				_local(root.id, own, _held(node.value, own), {})
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_locals_in(node[key], own)


func _local(name: String, own: Dictionary, held: Dictionary, its_kinds: Dictionary) -> void:
	own.held[name] = own.held.get(name, {}).merged(held)
	own.kinds[name] = own.kinds.get(name, {}).merged(its_kinds)


func _in_body(node, inside: String, own: Dictionary, its: Dictionary) -> void:
	if node is Array:
		for part in node:
			_in_body(part, inside, own, its)
		return
	if not node is Dictionary:
		return
	var out: Dictionary = its.changes
	match node.get("k", ""):
		"name", "attr":
			var name: String = node.get("id", node.get("name", ""))
			if _getters.has(name) and not (node.k == "name" and own.held.has(name)):
				its.calls.append(_getters[name])
		"return":
			if node.value != null:
				its.gives.append([node.value, own])
		"assign":
			var root := _plain(node.target)
			if root.k in ["name", "attr"]:
				var name := own_name(root)
				if name == "" and root.k == "attr":
					out[root.name] = out.get(root.name, 0) | SET
				elif name != "" and (root.k == "attr" or not own.held.has(name)):
					out[name] = out.get(name, 0) | SET
				if root.k == "attr":
					_mark_held(root.obj, own, out)
			else:
				_mark_held(root.obj if root.k in ["index", "data_get"] else root, own, out)
		"call":
			var c: Dictionary = node.callee
			var fn: String = c.id if c.k == "name" else (c.name if c.k == "attr" else "")
			its.calls.append(inside if fn == "super" else fn)
			its.calls.append(handed_function(node))
			if c.k == "attr" and PurrLowerLists.TAKES_FUNCTION.has(fn):   # (it runs what it's handed there: a lambda's is one `return`)
				for a in node.args:
					if a.k == "lambda" and a.has("value"):
						var given := own.duplicate(true)
						for p in a.params:
							given.held[p.name] = {}
							given.kinds[p.name] = _elements(kinds(c.obj, own.kinds))
						_in_body(a.value, inside, given, its)
			if fn in MOVERS:
				for name in MOVED:
					out[name] = SET
			if c.k == "attr" and fn in PurrLower.MUTATING_METHODS:
				_mark_held(c.obj, own, out)
			var taken: Dictionary = lower.written_by_name(fn)
			for i in taken:
				if i < node.args.size():
					_mark_held(node.args[i], own, out)
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_in_body(node[key], inside, own, its)


# What a change of the array or the object `e` changes: all that a local may be, or the place it is and any other of its type.
# What a function is handed is its caller's to say (_call)
func _mark_held(e: Dictionary, own: Dictionary, out: Dictionary) -> void:
	var base := e
	while base.k in ["attr", "index", "paren", "data_get", "data_some"]:
		if base.k == "attr" and own_name(base) != "":
			break
		base = base.e if base.k in ["paren", "data_some"] else base.obj
	if base.k == "name" and own.held.has(base.id):
		_merge(out, own.held[base.id])
		if _itself(e) != base:
			var names := {}
			_mark(e, names)
			names.erase(base.id)
			_merge(out, names)
			_mark_kinds(e, own.kinds, out)
		return
	_mark(e, out)
	_mark_kinds(e, own.kinds, out)


# ...and what is changed where a local that is given `e` is: {} for one made right there, which nothing else has
func _held(e: Dictionary, own: Dictionary) -> Dictionary:
	e = _itself(e)
	var out := {}
	if e.k == "ternary":
		_merge(out, _held(e.a, own))
		_merge(out, _held(e.b, own))
	elif e.k == "name" and own.held.has(e.id):
		_merge(out, own.held[e.id])
		if own.params.has(e.id):
			_mark_kinds(e, own.kinds, out)
	else:
		_mark(e, out)
		_mark_kinds(e, own.kinds, out)
	return out


# Every array of the type of `e`, as changed where it is
func _mark_kinds(e: Dictionary, locals: Dictionary, out: Dictionary) -> void:
	if not _made(e):
		for k: String in kinds(e, locals):
			out[k] = EDITED | REFILLED


# Methods that give a new array like what they're called on, and those that give an element
const LIKE := ["duplicate", "slice", "filter", "merged"]
const TAKES := ["front", "back", "pick_random", "pop_back", "pop_front", "pop_at", "get", "get_or_add", "max", "min", "reduce"]


# Whether `e` is made where it's written, so nothing else has it
func _made(e: Dictionary) -> bool:
	e = _itself(e)
	if e.k == "ternary":
		return _made(e.a) and _made(e.b)
	if e.k != "call":
		return e.k in ["array", "dictionary", "binary", "data_make"]
	var fn: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
	if not lower.has_function(fn):
		return not fn in TAKES
	return _makes(fn) and not (e.callee.k == "attr" and fn in TAKES)


# Whether every array that the functions named `fn` give is one they made
func _makes(fn: String) -> bool:
	if not _makes_all.has(fn):
		var gives: Array = _done_by(fn).gives
		_makes_all[fn] = false
		_makes_all[fn] = gives.all(func(one: Array) -> bool: return _held(one[0], one[1]).is_empty())
	return _makes_all[fn]


## The arrays and dictionaries `e` may be, by their types, "@" for one that isn't known: {} for a value. `locals` are those of the
## function it's written in: each one's type, or what it may be
func kinds(e: Dictionary, locals: Dictionary) -> Dictionary:
	e = _itself(e)
	match e.k:
		"name":
			if locals.has(e.id):
				return kind(locals[e.id]) if locals[e.id] is String else locals[e.id]
			_look()
			return _fields.get(e.id, {}).merged(_kinds_given(_getters.get(e.id, "")))
		"attr":
			_look()
			return _fields.get(e.name, {}).merged(_kinds_given(_getters.get(e.name, "")))
		"index", "data_get":
			return _elements(kinds(e.obj, locals))
		"ternary":
			return kinds(e.a, locals).merged(kinds(e.b, locals))
		"binary":
			return kinds(e.l, locals).merged(kinds(e.r, locals)) if e.op == "+" else {}
		"data_raw":
			return kind(e.type)
		"call":
			var fn: String = e.callee.id if e.callee.k == "name" else e.callee.get("name", "")
			var out := _kinds_given(fn)
			if e.callee.k == "attr" and (fn in LIKE or fn in TAKES):
				var its := kinds(e.callee.obj, locals)
				out = out.merged(its if fn in LIKE else _elements(its))
			return out
	return {}


func _kinds_given(fn: String) -> Dictionary:
	_look()
	var out := {}
	for body: Array in _bodies.get(fn, []):
		out.merge(kind(lower._ctx_type(body[1].get("of", body[1].ret), body[0])))
	return out


static func _elements(its: Dictionary) -> Dictionary:
	var out := {}
	for k: String in its:
		var g := PurrLower.parse_generic(k.substr(1))
		out.merge(kind(g[-1]) if not g.is_empty() else {"@": true} if k == "@" else {})
	return out


## The array or the dictionary that something of the type `t` is, as what changes it is known by: {} for a value
static func kind(t: String) -> Dictionary:
	t = t.trim_suffix("?")
	if not PurrLower.by_reference(t):
		return {}
	if "?" in t:
		return {"@": true}
	return {"@" + _plainly(t): true}


# An array of players or of an enum is one of numbers too, and one of a class's nodes one of nodes
static func _plainly(t: String) -> String:
	var g := PurrLower.parse_generic(t)
	if g.size() == 2:
		return "Array[%s]" % _plainly(g[1])
	if g.size() == 3:
		return "Dictionary[%s, %s]" % [_plainly(g[1]), _plainly(g[2])]
	return "int" if t == "PlayerID" or t.begins_with("Enum:") else "Entity" if t.begins_with("Entity:") else t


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


static func _itself(e: Dictionary) -> Dictionary:
	while e.k in ["paren", "data_some"]:
		e = e.e
	return e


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
func changed_in(nodes: Array, inside: String, locals := {}) -> Dictionary:
	var its := {"changes": {}, "calls": [], "gives": []}
	_look()
	var kinds_of := {}
	for name in locals:
		kinds_of[name] = kind(locals[name])
	_body(nodes, inside, {"cls": "", "held": {}, "kinds": kinds_of, "params": {}}, its)
	for fn in its.calls:
		_merge(its.changes, of(fn))
	return its.changes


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


## What `node` reads, by name and by type: what it names, and for a property what its getter reads, which Godot runs right there.
## `whole`: what's in the array it is too, not only what it's found by
func read_in(node, locals := {}, whole := true) -> Dictionary:
	_look()
	var out := names_in(node)
	_kinds_in(node if whole else _within(node), locals, out)
	var ask := out.keys()
	while not ask.is_empty():
		var getter: String = _getters.get(ask.pop_back(), "")
		if getter == "":
			continue
		for fn in _run_by([getter]):
			for body: Array in _bodies.get(fn, []):
				var more := names_in(body[1].body)
				_kinds_in(body[1].body, {}, more)
				for name in more:
					if not out.has(name):
						out[name] = true
						ask.append(name)
	return out


# What an expression is found by: `rows[at]` of `rows[at].tags`
static func _within(e: Dictionary) -> Array:
	e = _itself(e)
	return e.values().filter(func(part) -> bool: return part is Array or part is Dictionary)


# The types of the arrays and dictionaries that `node` names
func _kinds_in(node, locals: Dictionary, out: Dictionary) -> void:
	if node is Array:
		for part in node:
			_kinds_in(part, locals, out)
	elif node is Dictionary:
		if node.get("k", "") in ["name", "attr", "index", "data_get", "data_raw", "call"]:
			out.merge(kinds(node, locals))
		for key in node:
			if node[key] is Array or node[key] is Dictionary:
				_kinds_in(node[key], locals, out)


# Those of the functions named in `ask`, and of what they call
func _run_by(ask: Array) -> Dictionary:
	var out := {}
	while not ask.is_empty():
		var fn: String = ask.pop_back()
		if not out.has(fn) and lower.has_function(fn):
			out[fn] = true
			ask.append_array(_done_by(fn).calls)
	return out


## Whether nothing in `loop` gives the array found by `names` (`bag` and `items` of `bag.items`) another name, or puts another
## there: it's added to, asked and read by its elements. `own`: it's a local, which no other function has
func only_adds(loop: Dictionary, names: Array, inside: String, own: bool) -> bool:
	if not _only_adds(loop, names, own):
		return false
	if own:
		return true
	_look()
	var its := {"changes": {}, "calls": [], "gives": []}
	_in_body(loop, inside, {"cls": "", "held": {}, "kinds": {}, "params": {}}, its)
	for fn in _run_by(its.calls):
		for body: Array in _bodies.get(fn, []):
			var has := names_in(body[1].body)
			if names.any(func(n: String) -> bool: return has.has(n)):
				return false
	return true


func _only_adds(node, names: Array, own: bool) -> bool:
	if node is Array:
		return node.all(func(part) -> bool: return _only_adds(part, names, own))
	if not node is Dictionary:
		return true
	var parts: Dictionary = node
	match node.get("k", ""):
		"await":
			if not own:
				return false
		"var", "for", "bind":
			if node.name in names:
				return false
		"assign":
			var to := _plain(node.target)
			var name: String = to.get("id", to.get("name", ""))
			if to.k in ["name", "attr"] and name in names:
				if name != names[-1] or node.op != "+=":
					return false
				parts = {"on": to.get("obj"), "value": node.value}
		"index":
			parts = {"on": _found_through(node.obj, names), "index": node.index}
		"call":
			if node.callee.k == "attr":
				if not own and node.callee.name in ["emit", "emit_signal", "call", "callv"]:
					return false
				if not lower.has_function(node.callee.name):
					parts = {"on": _found_through(node.callee.obj, names), "args": node.args}
		"name":
			return node.id != names[-1]
		"attr":
			if node.name == names[-1]:
				return false
	return parts.values().all(func(part) -> bool: return not (part is Array or part is Dictionary) or _only_adds(part, names, own))


# What `e` is read from, where it's the array itself: an element or a method of it says nothing of who has it
static func _found_through(e: Dictionary, names: Array) -> Variant:
	var at := _plain(e)
	return at.get("obj") if at.k in ["name", "attr"] and at.get("id", at.get("name", "")) == names[-1] else e
