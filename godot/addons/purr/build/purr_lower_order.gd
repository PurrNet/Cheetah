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

# ...and those that make an array or a dictionary each time
const MAKERS := ["duplicate", "filter", "keys", "map", "merged", "range", "slice", "split", "values"]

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


## Whether `f` sets the field `name` to another array before it changes what it holds. `place`: how it writes the field of
## an object, `held.cards`
func sets_first(f: Dictionary, name: String, place := "") -> bool:
	for s in f.body:
		if s.k == "assign" and s.op == "=" and (own_name(s.target) == name or place != "" and text(PurrLowerLists.written(s.target)).trim_prefix("self.") == place):
			return true
		if changed_in([s], f.name).get(name, 0) & EDITED != 0:
			return false
	return false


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


# ---------------------------------------------------------------------------
# Arrays and dictionaries, which two names can hold as one (PurrLowerAliases)

## What an array a value is may be held by: a local's name or a field's
const LOCAL := 1
const FIELD := 2

var _gives := {}     # a function's name: the fields whose arrays it may return, and the numbers of the parameters
var _stores := {}    # a function's name: the parameters it keeps in a field, by number: those fields
var _waiting := {}   # a function's name: what waiting code does with each array it hands on (waiting)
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
	return _by_all_names(out)


## The fields that the statements `nodes`, and the functions they call, give the array one of `names` holds (`last = hand`).
## `locals`: the names around them that are no fields
func handed_in(nodes: Array, names: Array, inside: String, locals: Dictionary) -> Dictionary:
	var out := {}
	if names.is_empty():
		return out
	var held := {}
	for name in locals:
		held[name] = {}
	var bodies := [[nodes, inside, held]]
	for fn in _reached(nodes, inside):
		for f in _bodies.get(fn, []):
			var own := {}
			for p in f.params:
				own[p.name] = {}
			bodies.append([f.body, fn, own])
	var known := -1
	while known != out.size():
		known = out.size()
		for b in bodies:
			_handed(b[0], b[1], b[2], names, out)
	return out


func _handed(node, inside: String, held: Dictionary, names: Array, out: Dictionary) -> void:
	if node is Array:
		for part in node:
			_handed(part, inside, held, names, out)
		return
	if not node is Dictionary or node.get("k", "") == "lambda":
		return
	var has := func(value) -> bool: return sources(value, held, inside).keys().any(func(n) -> bool: return names.has(n) or out.has(n))
	match node.get("k", ""):
		"var":
			held[node.name] = sources(node.value, held, inside)
		"for":
			held[node.name] = {}
		"assign":
			var into := own_name(node.target)
			if node.op == "=" and _plain(node.target).k == "name" and held.has(into):
				held[into] = held[into].merged(sources(node.value, held, inside))
			elif node.op == "=" and has.call(node.value):
				var root := _plain(node.target)
				while root.k in ["index", "paren"]:
					root = root.e if root.k == "paren" else root.obj
				if root.k in ["name", "attr"]:
					out[root.id if root.k == "name" else root.name] = true
		"call":
			var fn: String = node.callee.id if node.callee.k == "name" else (node.callee.name if node.callee.k == "attr" else "")
			var kept := stores(fn)
			for i in kept:
				if i < node.args.size() and has.call(node.args[i]):
					out.merge(kept[i])
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_handed(node[key], inside, held, names, out)


# The names of the functions a call of which may run in `nodes`, and in those
func _reached(nodes, inside: String) -> Dictionary:
	of("")   # (_bodies)
	var ask := []
	_in_body(nodes, inside, {}, {}, ask)
	return _run_by(ask)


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


## Whether the statements `nodes` read what one of `readers` holds after they change it by one of `changers`, which holds
## the same array. `how`: changed where it is, or set to another
func seen_after(nodes: Array, changers: Array, readers: Array, inside: String, how := EDITED) -> bool:
	if changers.is_empty() or readers.is_empty():
		return false
	return _seen(nodes, changers, readers, inside, how, false) == 2


# 0 for unchanged after these, 1 for changed, 2 for changed and then read
func _seen(nodes: Array, changers: Array, readers: Array, inside: String, how: int, changed: bool) -> int:
	for s in nodes:
		var blocks := []     # the statements in this one, and what it works out before them
		var ahead: Variant = s
		match s.k:
			"if":
				blocks = s.branches.map(func(b: Array) -> Array: return b[1]) + ([s.else_body] if s.else_body != null else [])
				ahead = s.branches.map(func(b: Array) -> Dictionary: return b[0])
			"match":
				blocks = s.branches.map(func(b: Dictionary) -> Array: return b.body)
				ahead = [s.subject] + s.branches.map(func(b: Dictionary) -> Array: return [b.patterns, b.guard])
			"for", "while":
				blocks = [s.body]
				ahead = s.iter if s.k == "for" else s.cond
			"assign":
				var into := own_name(s.target)
				var from := own_name(s.value)
				# (`tags = given`, where `given` is what `tags` held: they're one again. `tags = []`: nothing has its old one)
				if s.op == "=" and (changers.has(into) and readers.has(from) or readers.has(into) and (changers.has(from) or not _names_one(s.value, readers) and _reached(s.value, inside).is_empty())):
					changed = false
					continue
		var fns := _reached(ahead, inside)
		var reads := _names_one(ahead, readers) or fns.keys().any(func(fn: String) -> bool: return _bodies[fn].any(func(f: Dictionary) -> bool: return _names_one(f.body, readers)))
		var now := changed_in([ahead], inside)
		var changes := changers.any(func(n: String) -> bool: return now.get(n, 0) & how != 0)
		if reads and (changed or changes and not fns.is_empty()):
			return 2
		changed = changed or changes
		var out := changed
		for turn in 2 if s.k in ["for", "while"] else 1:
			for block in blocks:
				var after := _seen(block, changers, readers, inside, how, out if s.k in ["for", "while"] else changed)
				if after == 2:
					return 2
				out = out or after == 1
		if s.k == "for" and readers.has(PurrLowerAliases._last(s.iter)):   # (each turn asks the array it goes through again)
			var turned := changed_in(_before_a_turn(s.body), inside)
			if changers.any(func(n: String) -> bool: return turned.get(n, 0) & how != 0):
				return 2
		changed = out
	return 1 if changed else 0


# What of a loop's body another turn may come after: not a branch that ends in `break` or `return`
static func _before_a_turn(stmts: Array) -> Array:
	if not stmts.is_empty() and stmts.back().k in ["break", "return"]:
		return []
	return stmts.map(func(s: Dictionary) -> Dictionary: return s if s.k != "if" else s.merged({"branches": s.branches.map(func(b: Array) -> Array: return [b[0], _before_a_turn(b[1])]),
		"else_body": _before_a_turn(s.else_body) if s.else_body != null else null}, true))


static func _names_one(node, names: Array) -> bool:
	var found := names_in(node)
	return names.any(func(name: String) -> bool: return found.has(name))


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
			var fn: String = e.callee.id if e.callee.k == "name" else (e.callee.name if e.callee.k == "attr" else "")
			var out := {}
			for name in gives(inside if fn == "super" else fn):
				if name is int:
					if name < e.args.size():
						out.merge(sources(e.args[name], held, inside))
				else:
					out[name] = FIELD
			return out
	return {}


## Whether the array or the dictionary `e` gives is surely one made there, which nothing else has: `[1, 2]`, `tags.slice(1)`,
## or a call of a function whose every `return` is such a one
func makes(e, seen := {}) -> bool:
	match e.k if e != null else "":
		"paren":
			return makes(e.e, seen)
		"ternary":
			return makes(e.a, seen) and makes(e.b, seen)
		"array", "dictionary":
			return true
		"binary":
			return e.op == "+"
		"call":
			var fn: String = e.callee.id if e.callee.k == "name" else (e.callee.name if e.callee.k == "attr" else "")
			if not lower.has_function(fn):
				return fn in MAKERS or e.callee.k == "name" and PurrLower.PACKED_ARRAYS.has(fn)
			if seen.has(fn) or e.callee.k == "attr" and own_name(e.callee) == "":   # (`rows.back()` may be Godot's own)
				return false
			seen[fn] = true
			of(fn)   # (_bodies)
			return _bodies.get(fn, []).all(func(f: Dictionary) -> bool: return f.read and _returned(f.body).all(func(value) -> bool: return makes(value, seen)))
	return false


# What each `return` in these statements gives
static func _returned(node) -> Array:
	if not node is Array and not node is Dictionary or node is Dictionary and node.get("k", "") == "lambda":
		return []
	if node is Dictionary and node.get("k", "") == "return":
		return [node.value]
	return (node if node is Array else node.values()).reduce(func(out: Array, part) -> Array: return out + _returned(part), [])


## The fields whose arrays a call of `fn` may return, and by number the parameters it may give back
func gives(fn: String) -> Dictionary:
	_look(fn)
	return _gives.get(fn, {})


## The parameters `fn` keeps in a field, by number, and those fields
func stores(fn: String) -> Dictionary:
	_look(fn)
	return _stores.get(fn, {})


## What code that waits does with an array `fn` is handed, by the parameter's number: {in, late, edits}. `in`: the function
## that waits, `fn` or one it hands the array to. `late`: read after a wait. `edits`: changed where it is
func waiting(fn: String) -> Dictionary:
	if _waiting.has(fn):
		return _waiting[fn]
	_waiting[fn] = {}
	if not lower.has_function(fn):
		return {}
	of(fn)   # (_bodies)
	var out := {}
	for f in _bodies.get(fn, []):
		if not f.read:
			continue
		var waits := _awaits(f.body)
		for i in f.params.size():
			var param: Dictionary = f.params[i]
			if param.type != "" and not PurrLower.by_reference(param.type):
				continue
			var names := {param.name: true}
			var use := {"in": fn, "late": waits and _late(f.body, names, [false], fn), "edits": waits and changed_in(f.body, fn).get(param.name, 0) & (SET | EDITED) == EDITED}
			_on(f.body, names, waits, use)
			if use.late or use.edits:
				out[i] = use
	_waiting[fn] = out
	return out


# What the functions `node` hands one of `names` do with it: `func fire(at): volley(at)`
func _on(node, names: Dictionary, waits: bool, use: Dictionary) -> void:
	if node is Array:
		for part in node:
			_on(part, names, waits, use)
		return
	if not node is Dictionary:
		return
	if node.get("k", "") == "call" and node.callee.k in ["name", "attr"]:
		var next := waiting(node.callee.id if node.callee.k == "name" else node.callee.name)
		for i in next:
			if i < node.args.size() and names.has(own_name(node.args[i])) and next[i].late:
				use.late = true
				if not waits:
					use["in"] = next[i]["in"]
	for key in node:
		if node[key] is Array or node[key] is Dictionary:
			_on(node[key], names, waits, use)


static func _awaits(node) -> bool:
	if node is Array:
		return node.any(_awaits)
	return node is Dictionary and node.get("k", "") != "lambda" and (node.get("k", "") == "await" or node.values().any(_awaits))


# Whether `nodes` read one of `names` after a wait. `waited`: whether one came before, and whether one has when they're over
func _late(nodes: Array, names: Dictionary, waited: Array, inside: String) -> bool:
	for s in nodes:
		if s.k == "var" and s.value != null and sources(s.value, {}, inside).keys().any(func(n: String) -> bool: return names.has(n)):
			names[s.name] = true   # (another name for it)
		var blocks := []
		var ahead: Variant = s
		match s.k:
			"if":
				blocks = s.branches.map(func(b: Array) -> Array: return b[1]) + ([s.else_body] if s.else_body != null else [])
				ahead = s.branches.map(func(b: Array) -> Dictionary: return b[0])
			"match":
				blocks = s.branches.map(func(b: Dictionary) -> Array: return b.body)
				ahead = [s.subject] + s.branches.map(func(b: Dictionary) -> Array: return [b.patterns, b.guard])
			"for", "while":
				blocks = [s.body]
				ahead = s.iter if s.k == "for" else s.cond
				# (`for n in at` goes through it as it is at each turn, and `while` asks again)
				if _awaits(s.body) and (s.k == "while" or names.has(own_name(s.iter))) and _names_one(ahead, names.keys()):
					return true
		if waited[0] and _names_one(ahead, names.keys()):
			return true
		waited[0] = waited[0] or _awaits(ahead)
		var before: bool = waited[0] or s.k in ["for", "while"] and _awaits(s.body)
		for block in blocks:
			var own := [before]
			if _late(block, names, own, inside):
				return true
			waited[0] = waited[0] or own[0]
	return false


func _look(fn: String) -> void:
	if _asked.has(fn) or not lower.has_function(fn):
		return
	_asked[fn] = true
	of(fn)   # (_bodies)
	_gives[fn] = {}
	_stores[fn] = {}
	for f in _bodies.get(fn, []):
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
			var other: String = node.callee.id if node.callee.k == "name" else (node.callee.name if node.callee.k == "attr" else "")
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
