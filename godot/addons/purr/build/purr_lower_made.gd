## Where a scene that code instantiates is spawned, and what the code asks of it from there to the end of the tick.
##
## `var b := scene.instantiate() as Ball` starts with the values the scene has. The lines up to `add_child(b)`, and those right
## after it, that only say what `b` is made with (its place, its script's own fields, its owner) change those values, and one
## Spawn takes them all. From there on `b` is a node like any other, by the name its entity has (`b__ent`): purrc finds what a
## tick has just made. A line before `add_child(b)` that already needs the node (`b.linear_velocity = v`, `target = b`) has the
## Spawn right before it, where nothing after it can leave `b` out of the match.
## `ctx` is a PurrLowerCtx, not named, as a cycle of names leaks the scripts at exit.
@tool
class_name PurrLowerMade
extends RefCounted

const ADDS := ["add_child", "add_sibling"]
const OUTSIDE := 1   # What a name's node may be at a line (ways): not in the scene yet, added there, or another node
const ADDED := 2
const OTHER := 4
const PLACES := ["position", "global_position", "rotation", "global_rotation", "rotation_degrees", "global_rotation_degrees",
	"quaternion", "basis", "global_basis", "transform", "global_transform", "translate", "global_translate", "translate_object_local",
	"rotate", "rotate_x", "rotate_y", "rotate_z", "rotate_object_local", "look_at", "look_at_from_position"]


## Before the game is lowered: a line that waits for the frame to add a node (`add_child.call_deferred(b)`,
## `call_deferred("add_child", b)`, `Callable(self, "add_child").call_deferred(b)`, `(func(): add_child(b)).call_deferred()`)
## adds it, as the match does so when the tick ends, and a local that names one of the tree's own nodes
## (`var world := get_tree().current_scene`) is that where the lines after it use it
static func prepare(scripts: Array) -> void:
	var own_owner: bool = scripts.any(func(c: Dictionary) -> bool: return ([c] + c.classes).any(func(holder: Dictionary) -> bool:
		return holder.fields.any(func(f: Dictionary) -> bool: return f.name == "owner")))
	for c: Dictionary in scripts:
		for holder: Dictionary in [c] + c.classes:
			for f: Dictionary in holder.funcs:
				if f.read:
					var taken: Dictionary = PurrLowerFunctions._set_again(f.body)
					for p: Dictionary in f.params:
						taken[p.name] = p.type
					if own_owner:
						taken[OWN_OWNER] = ""
					f.body = _plain(f.body, taken)


# (no name a script can write: some class of the game's has an `owner` of its own, which isn't a node's)
const OWN_OWNER := ".owner"


# `taken`: the names that aren't one thing all through the function, its parameters among them, each with its type
static func _plain(stmts: Array, taken: Dictionary) -> Array:
	var out := []
	for i in stmts.size():
		var s: Dictionary = stmts[i]
		if s.k == "var" and s.value != null and not taken.has(s.name) and (is_get_tree(s.value) or tree_of(s.value) != "" and not (tree_of(s.value) == "owner" and (taken.has("owner") or _told(s.value, taken) or _own_owner(s, taken)))):
			var rest := stmts.slice(i + 1)
			var of := owned_by(s.value)
			if tree_of(s.value) == "owner" and _calls(of):   # (`var level := pick().owner`: what the script's function does is done here, and once)
				var at := {"line": s.value.line, "col": s.value.col}
				out.append(s.merged({"type": "", "value": of, "inferred": true}, true))
				return out + _plain(_put_for(rest, s.name, {"k": "attr", "obj": {"k": "name", "id": s.name}.merged(at), "name": "owner"}.merged(at)), taken)
			if not _in_view(rest, s.name):
				return out + _plain(_put_for(rest, s.name, s.value), taken)
		match s.k:
			"expr":
				if s.e.k == "call":
					s.e = _at_once(s.e)
			"if":
				for b: Array in s.branches:
					b[1] = _plain(b[1], taken)
				if s.else_body != null:
					s.else_body = _plain(s.else_body, taken)
			"while", "for", "for_place":
				s.body = _plain(s.body, taken)
			"match":
				for b: Dictionary in s.branches:
					b.body = _plain(b.get("body", []), taken)
		out.append(s)
	return out


# Whether an `owner` is one of the things a signal tells, and no node's: `details.owner`, the link that an agent got to
static func _told(e: Dictionary, taken: Dictionary) -> bool:
	return str(taken.get(owned_by(e).get("id", ""), "-")) in ["", "Dictionary"]


# Whether the `owner` a local is given may be a field of a class of the game's: the local's type doesn't say it's a node
static func _own_owner(s: Dictionary, taken: Dictionary) -> bool:
	var of := owned_by(s.value)
	return not of.is_empty() and (taken.has(OWN_OWNER) or s.type in ["int", "float", "bool", "String", "PlayerID"]) and not s.type.begins_with("Node")


# Whether an expression calls more than what finds a node
static func _calls(e: Variant) -> bool:
	if e is Array:
		return e.any(_calls)
	if not e is Dictionary:
		return false
	if e.get("k", "") == "call" and not e.callee.get("name", e.callee.get("id", "")) in ["get_node", "get_node_or_null", "get_parent", "get_child", "find_child"]:
		return true
	return e.values().any(_calls)


# The call that a deferred one makes, where that adds a node
static func _at_once(e: Dictionary) -> Dictionary:
	var c: Dictionary = e.callee
	if not (c.k == "name" and c.id == "call_deferred" or c.k == "attr" and c.name == "call_deferred"):
		return e
	var to: Dictionary = c.get("obj", {})   # (`holder.add_child` of `holder.add_child.call_deferred(b)`)
	var given: Array = e.args
	if not given.is_empty() and given[0].k == "str" and given[0].text in ADDS:
		var at := {"line": c.line, "col": c.col}
		to = {"k": "name", "id": given[0].text}.merged(at) if to.is_empty() else {"k": "attr", "obj": to, "name": given[0].text}.merged(at)
		given = given.slice(1)
	elif to.get("k", "") == "call" and to.callee.k == "attr" and to.callee.name == "bind":   # `add_child.bind(b).call_deferred()`
		given = given + to.args
		to = to.callee.obj
	if to.get("k", "") == "call" and to.callee.k == "name" and to.callee.id == "Callable" and to.args.size() == 2 and to.args[1].k == "str":
		to = {"k": "attr", "obj": to.args[0], "name": to.args[1].text, "line": to.line, "col": to.col}   # `Callable(self, "add_child")`
	if to.get("k", "") == "paren" and given.is_empty() and uncast(to).k == "lambda":   # `(func(): add_child(b)).call_deferred()`
		var fn := uncast(to)
		var body: Array = fn.get("body", [])
		var does: Dictionary = fn.get("does", body[0].e if body.size() == 1 and body[0].k == "expr" else {})
		if does.get("k", "") == "call":
			to = does.callee
			given = does.args
	if given.is_empty() or not (to.get("k", "") == "name" and to.id in ADDS or to.get("k", "") == "attr" and to.name in ADDS):
		return e
	return e.merged({"callee": to, "args": given, "wrote": text(e)}, true)


# Whether a view, whose lines are kept as the script has them, uses `name`
static func _in_view(node: Variant, name: String) -> bool:
	if node is Array:
		return node.any(func(part: Variant) -> bool: return _in_view(part, name))
	if not node is Dictionary:
		return false
	return node.get("toks") is Array and node.toks.any(func(t: Dictionary) -> bool: return t.get("text", "") == name) \
		or node.values().any(func(part: Variant) -> bool: return (part is Array or part is Dictionary) and _in_view(part, name))


# `value` in place of each use of `name`
static func _put_for(node: Variant, name: String, value: Dictionary) -> Variant:
	if node is Array:
		return node.map(func(part: Variant) -> Variant: return _put_for(part, name, value))
	if not node is Dictionary:
		return node
	if _is(node, name):
		return value.merged({"line": node.line, "col": node.col}, true)
	var out := {}
	for key in node:
		out[key] = _put_for(node[key], name, value) if node[key] is Array or node[key] is Dictionary else node[key]
	return out


## Which of the tree's own nodes an expression is, "" for none: "root", "current_scene", or "owner" of a node (owned_by)
static func tree_of(e: Dictionary) -> String:
	e = uncast(e)
	var called: bool = e.k == "call" and e.args.is_empty()
	var c: Dictionary = e.callee if called else e
	var name: String = c.name if c.k == "attr" else c.id if c.k == "name" else ""
	if called:   # Godot's getters, which are the same
		name = {"get_root": "root", "get_current_scene": "current_scene", "get_owner": "owner"}.get(name, "")
	return name if name == "owner" or name in ["root", "current_scene"] and c.k == "attr" and is_get_tree(c.obj) else ""


## Whose `owner` an expression that is one is, {} for this node's
static func owned_by(e: Dictionary) -> Dictionary:
	e = uncast(e)
	var of: Dictionary = (e.callee if e.k == "call" else e).get("obj", {})
	return {} if of.get("k", "") == "name" and of.id == "self" else of


## `get_tree()` (or `self.get_tree()`)
static func is_get_tree(e: Dictionary) -> bool:
	if e.get("k", "") != "call" or not e.args.is_empty():
		return false
	var c: Dictionary = e.callee
	return c.k == "name" and c.id == "get_tree" or c.k == "attr" and c.name == "get_tree" and c.obj.k == "name" and c.obj.id == "self"


## An expression without its casts and parentheses
static func uncast(e: Dictionary) -> Dictionary:
	while e.k == "paren" or e.k == "binary" and e.op == "as":
		e = e.e if e.k == "paren" else e.l
	return e


## The call in a line that adds `name` to the scene, {} for any other line
static func adds(s: Dictionary, name: String) -> Dictionary:
	if s.k != "expr" or s.e.k != "call" or s.e.args.is_empty() or s.e.args[0].k != "name" or s.e.args[0].id != name:
		return {}
	var c: Dictionary = s.e.callee
	return s.e if c.k == "name" and c.id in ADDS or c.k == "attr" and c.name in ADDS else {}


## Works out where the Spawn of `name` goes in the lines after the one that instantiates it: `sp.spawns`, each {early: the line
## it's written before, or {}, where the one that adds it puts it under what it's added to; until: the line it's written after;
## add: the call that adds it; kept: whether a line after it uses it}, one for each branch that adds it. `sp.outer`: a line past
## the block of one uses it. `sp.asked`: what needs it where it can't be there yet. `given`: the fields with a node of the scene's that every way here has set
static func plan(ctx: RefCounted, sp: Dictionary, rest: Array, name: String, given := {}) -> void:
	var early := -1
	var asked := {}
	sp.given = given.duplicate()
	for i in rest.size():
		var s: Dictionary = rest[i]
		var add := adds(s, name)
		if sp.maybe.any(func(e: Dictionary) -> bool: return is_same(e, add)):
			sp.outer = true
			sp.spawns.append({"early": {}, "until": s, "add": add, "kept": true})
			return
		if not add.is_empty():
			var until := i
			if early >= 0 and leaves(rest.slice(early, i)):
				early = -1   # (the line that needs it is said: PurrLowerCtx._name)
				sp.asked.append(asked)
			while early < 0 and until + 1 < rest.size() and _only_sets(ctx, sp, rest[until + 1], name):
				until += 1
			sp.spawns.append({"early": rest[early] if early >= 0 else {}, "until": rest[until], "add": add,
				"kept": early >= 0 or PurrLowerOrder.names_in(rest.slice(until + 1)).has(name) or _in_view(rest.slice(until + 1), name)})
			return
		var blocks := blocks_of(s)
		if blocks.any(func(b: Array) -> bool: return adds_in(b, name)):
			if early >= 0 and _sure(rest.slice(early), name):
				_early(sp, rest[early])
				return
			if early >= 0:
				sp.asked.append(asked)
			var here: Dictionary = sp.given.duplicate()
			var was := [sp.spawns.size(), sp.asked.size(), sp.outer]
			for b: Array in blocks:
				plan(ctx, sp, b, name, here)
			if early < 0 and sp.asked.size() > was[1] and _sure(rest.slice(i), name):   # (one of them needs it, and it's added past that)
				sp.spawns.resize(was[0])
				sp.asked.resize(was[1])
				sp.outer = was[2]
				_early(sp, s)
				return
			sp.outer = sp.outer or PurrLowerOrder.names_in(rest.slice(i + 1)).has(name)
			var on: int = ways([s], name).on
			if on & ADDED and not (on & OUTSIDE and adds_in(rest.slice(i + 1), name)):
				return
			sp.given = here   # (the lines after are for the ways that haven't added it)
			early = -1
			continue
		if early < 0:
			asked = asks(ctx, sp, s, name)
			if not asked.is_empty():
				early = i
			elif s.k == "assign" and s.op == "=" and s.target.k == "attr" and _is(s.target.obj, name):
				sp.given[s.target.name] = true
	if early >= 0:
		sp.asked.append(asked)


# The Spawn of a node right before `s`, a line that needs it. Each line that adds it puts it where it goes
static func _early(sp: Dictionary, s: Dictionary) -> void:
	sp.spawns.append({"early": s, "until": s, "add": {}, "kept": true})


# Whether each way through these lines adds `name` once
static func _sure(stmts: Array, name: String) -> bool:
	var said := {}
	var to := ways(stmts, name, OUTSIDE, said)
	return not (to.on | to.out | to.next) & ~ADDED and not ["left", "twice", "loops", "maybe"].any(func(k: String) -> bool: return said.has(k))


## Says where `rest`, the lines after the one that instantiates `name`, adds it more than once, and finds those that add it where
## a line above may have
static func once(ctx: RefCounted, sp: Dictionary, rest: Array, name: String) -> void:
	var said := {}
	ways(rest, name, OUTSIDE, said)
	sp.maybe = said.get("maybe", [])
	if said.has("twice"):
		ctx.err(said.twice, "PGD0061", "`%s` is in the scene already, so `%s` can't add it. To put it under another node, use `%s.reparent(parent, false)`." % [name, text(said.twice), name])
	elif said.has("loops"):
		ctx.err(said.loops, "PGD0061", "`%s` adds one node each time its loop runs. Instantiate the scene in the loop, for a node each time, or add it once." % text(said.loops))
	elif said.has("mixed"):
		ctx.err(said.mixed, "PGD0061", "`%s` may be in the scene here or not: a line above adds it at times, and `%s` adds it at others. Set it up above the first line that adds it, or below the last." % [name, text(said.maybe[0])])


## An expression as the script has it, what is long left out: `holder.add_child(b)`
static func text(e: Dictionary) -> String:
	if e.has("wrote"):
		return e.wrote
	match e.k:
		"name":
			return e.id
		"attr":
			return text(e.obj) + "." + e.name
		"paren":
			return "(%s)" % text(e.e)
		"call":
			return "%s(%s)" % [text(e.callee), ", ".join(e.args.map(text))]
		"str":
			return "\"%s\"" % e.text
		"lambda":
			return "func():" + (e.raw if e.raw != "" else " ...")
	return "..."


## Says what `add_child(node)` takes where no line here instantiates the node, false for any other call
static func other(ctx: RefCounted, e: Dictionary, how: String) -> bool:
	if not how in ADDS or e.args.is_empty():
		return false
	var node: Dictionary = e.args[0]
	while node.k == "paren" or node.k == "binary" and node.op == "as":
		node = node.e if node.k == "paren" else node.l
	var said := "`%s` takes a node that this function instantiates: `var made := scene.instantiate() as Enemy`, then `%s(made)`." % [text(e), how]
	if node.k != "name" or ctx.locals.get(node.id, "") != "Failed":   # (one that couldn't be instantiated is said there)
		ctx.err(e, "PGD0061", said if node.k == "call" else said + " To put a node of the match under another, use `%s.reparent(parent, false)`." % text(node))
	return true


## Whether `name` is added where the ways through these lines lead: past them (`on`), out of the loop they are in (`out`), to
## its next round (`next`), each OUTSIDE, ADDED or both, from one that is as `was` says. `said` gets the first line that adds it
## where it's in the scene already: `twice`, or `loops`, where each round of a loop does. And `maybe`: the lines that add it where
## only some ways to them have, `mixed`: a line that uses it on such ways, before one of those, and `left`: that a way leaves the
## function, or the tick, without it
static func ways(stmts: Array, name: String, was := OUTSIDE, said := {}) -> Dictionary:
	var to := {"on": was, "out": 0, "next": 0}
	for s: Dictionary in stmts:
		if to.on == 0:
			break
		if not adds(s, name).is_empty():
			if not to.on & OUTSIDE:
				said.get_or_add("twice", s.e)
			elif to.on != OUTSIDE:
				if not said.get_or_add("maybe", []).any(func(e: Dictionary) -> bool: return is_same(e, s.e)):
					said.maybe.append(s.e)
				if said.has("used"):
					said.get_or_add("mixed", said.used)
			to.on = ADDED
			continue
		if to.on & OUTSIDE and to.on != OUTSIDE and _uses(s, name):
			said.get_or_add("used", s)
		match s.k:
			"assign":
				if _is(s.target, name):   # (another node, which has a parent)
					to.on = OTHER
			"return", "await":
				if to.on & OUTSIDE:
					said.left = true
				if s.k == "return":
					to.on = 0
			"break":
				to.out |= to.on
				to.on = 0
			"continue":
				to.next |= to.on
				to.on = 0
			"if", "match":
				var on: int = 0 if _one_runs(s) else to.on
				for b: Array in blocks_of(s):
					var its := ways(b, name, to.on, said)
					on |= its.on
					to.out |= its.out
					to.next |= its.next
				to.on = on
			"while", "for":
				var first := ways(s.body, name, to.on, said)
				var round: int = first.on | first.next
				if round != 0 and not round & OUTSIDE and not said.has("twice"):
					var second := {}
					ways(s.body, name, round, second)
					if second.has("twice"):
						said.get_or_add("loops", second.twice)
				if to.on | round != to.on:
					ways(s.body, name, to.on | round, said)
				to.on |= round | first.out
	return to


# Whether one of the blocks of an `if` or a `match` runs whatever it's given
static func _one_runs(s: Dictionary) -> bool:
	if s.k == "if":
		return s.else_body != null
	return s.branches.any(func(b: Dictionary) -> bool:
		return b.guard == null and b.patterns.any(func(p: Dictionary) -> bool: return p.k == "bind" or p.k == "name" and p.id == "_"))


## `add_child(scene.instantiate() as Enemy)`, a scene instantiated where it's added: its node in a `var`, then the line that
## adds it. `stmts` as they are where no line does that
static func named(ctx: RefCounted, stmts: Array) -> Array:
	var out := []
	for s: Dictionary in stmts:
		var call: Dictionary = s.e if s.k == "expr" and s.e.k == "call" else {}
		if call.is_empty() or call.args.is_empty() or not (call.callee.get("id", "") in ADDS or call.callee.get("name", "") in ADDS) or not _instantiates(call.args[0]):
			out.append(s)
			continue
		var name: String = ctx._named_once("made__new")
		var at := {"line": call.args[0].line, "col": call.args[0].col}
		out.append({"k": "var", "name": name, "type": "", "value": call.args[0], "inferred": true, "unnamed": true, "line": s.line, "col": s.col})
		out.append(s.merged({"e": call.merged({"args": [{"k": "name", "id": name}.merged(at)] + call.args.slice(1)}, true)}, true))
	return out if out.size() > stmts.size() else stmts


static func _instantiates(e: Dictionary) -> bool:
	while e.k == "paren" or e.k == "binary" and e.op == "as":
		e = e.e if e.k == "paren" else e.l
	return e.k == "call" and e.callee.k == "attr" and e.callee.name == "instantiate"


# Whether a line itself uses `name`, whatever the lines in its blocks do
static func _uses(node: Variant, name: String) -> bool:
	if node is Array:
		return node.any(func(part: Variant) -> bool: return _uses(part, name))
	if not node is Dictionary:
		return false
	if _is(node, name):
		return true
	for key in node:
		var part: Variant = node[key]
		if key == "branches":
			part = part.map(func(b: Variant) -> Variant: return b[0] if b is Array else b)
		if not key in ["body", "else_body"] and (part is Array or part is Dictionary) and _uses(part, name):
			return true
	return false


## Whether line `i` of `stmts` (each line and those in its blocks, in order) comes before the last Spawn of the plan, or into it
static func with_spawn(sp: Dictionary, stmts: Array, i: int) -> bool:
	return stmts.slice(i).any(func(s: Dictionary) -> bool:
		return sp.spawns.any(func(one: Dictionary) -> bool: return is_same(s, one.until if one.early.is_empty() else one.early)))


## The blocks right in a statement: an `if`'s branches, a loop's body
static func blocks_of(s: Dictionary) -> Array:
	match s.k:
		"if":
			return s.branches.map(func(b: Array) -> Array: return b[1]) + ([s.else_body] if s.else_body != null else [])
		"while", "for":
			return [s.body]
		"match":
			return s.branches.map(func(b: Dictionary) -> Array: return b.get("body", []))
	return []


static func adds_in(stmts: Array, name: String) -> bool:
	return stmts.any(func(s: Dictionary) -> bool:
		return not adds(s, name).is_empty() or blocks_of(s).any(func(b: Array) -> bool: return adds_in(b, name)))


## Whether these lines may end the function, the loop they are in, or the tick
static func leaves(stmts: Array, looped := false) -> bool:
	return stmts.any(func(s: Dictionary) -> bool:
		return s.k in ["return", "await"] or s.k in ["break", "continue"] and not looped \
			or blocks_of(s).any(func(b: Array) -> bool: return leaves(b, looped or s.k in ["while", "for"])))


## The first thing in `node` (a line, an expression, a list of them) that needs the entity `name` is, {} where there is none:
## anything but what it's made with, set or read back
static func asks(ctx: RefCounted, sp: Dictionary, node: Variant, name: String) -> Dictionary:
	if node is Array:
		for part in node:
			var found := asks(ctx, sp, part, name)
			if not found.is_empty():
				return found
		return {}
	if not node is Dictionary:
		return {}
	var k: String = node.get("k", "")
	if k in ["assign", "expr"]:
		if not adds(node, name).is_empty():
			return {}
		if _sets(ctx, sp, node, name):
			return asks(ctx, sp, node.value if k == "assign" else node.e.args.slice(1 if _of_world(node.e, name) else 0), name)
	if k == "attr" and _is(node.obj, name):
		return {} if _reads(ctx, sp, node.name) and (sp.given.has(node.name) or not scenes_own(ctx, sp, node.name)) else node
	if _is(node, name):
		return node
	for key in node:
		var found := asks(ctx, sp, node[key], name) if node[key] is Array or node[key] is Dictionary else {}
		if not found.is_empty():
			return found
	return {}


## What a place is of `name` itself: `b.position` of `b.position.x`, {} where it isn't one of its
static func first_of(place: Dictionary, name: String) -> Dictionary:
	while place.k in ["attr", "index", "paren"]:
		if place.k == "attr" and _is(place.obj, name):
			return place
		place = place.e if place.k == "paren" else place.obj
	return {}


static func _is(e: Dictionary, name: String) -> bool:
	return e.get("k", "") == "name" and e.id == name and not e.has("own")


# `Visibility.set_group(b, group)`, `Chunks.attach(b, chunk)`, `Chunks.set_viewer(b, player)`
static func _of_world(e: Dictionary, name: String) -> bool:
	return e.k == "call" and e.callee.k == "attr" and e.callee.obj.k == "name" and not e.args.is_empty() and _is(e.args[0], name) \
		and (e.callee.obj.id == "Visibility" and e.callee.name == "set_group" or e.callee.obj.id == "Chunks" and e.callee.name in ["attach", "set_viewer"])


# Whether a line is one PurrLowerCtx._spawn_assign and _spawn_call take
static func _sets(ctx: RefCounted, sp: Dictionary, s: Dictionary, name: String) -> bool:
	if s.k == "assign":
		var place := first_of(s.target, name)
		if place.is_empty():
			return false
		var of: String = place.name
		if not is_same(place, s.target):   # `b.position.x = 3.0`, `b.items[2] = 4`
			return _reads(ctx, sp, of) and asks(ctx, sp, s.target, name).is_empty()
		if s.op != "=" and not asks(ctx, sp, s.target, name).is_empty():
			return false
		return of == "process_mode" or _reads(ctx, sp, of) or not sp.flat and of in ["rotation", "rotation_degrees"] and s.op == "="
	return s.e.k == "call" and s.e.callee.k == "attr" and _is(s.e.callee.obj, name) \
		and s.e.callee.name in ["give_ownership", "remove_ownership", "set_multiplayer_authority"] or _of_world(s.e, name)


static func _reads(ctx: RefCounted, sp: Dictionary, of: String) -> bool:
	return of in ["position", "global_position"] or of in (["rotation", "global_rotation"] if sp.flat else ["quaternion"]) \
		or ctx.lower._classes[sp.cls].fields.has(of)


## Whether a field of the root's may hold a node of its own scene, which is there only once the scene is made
static func scenes_own(ctx: RefCounted, sp: Dictionary, of: String) -> bool:
	return ctx.lower._classes[sp.cls].fields.get(of, {}).get("export", false) and ctx.lower._links_in(sp.cls, of)


# Whether a line after the one that adds it says what it's made with and no more, so that the Spawn can come after it
static func _only_sets(ctx: RefCounted, sp: Dictionary, s: Dictionary, name: String) -> bool:
	if not s.k in ["assign", "expr"] or not _sets(ctx, sp, s, name) or s.k == "expr" and s.e.callee.name != "give_ownership" \
			or s.k == "assign" and (s.op != "=" or s.target.k != "attr" or not _is(s.target.obj, name) or s.target.name == "global_rotation"):
		return false
	var given: Variant = s.value if s.k == "assign" else s.e.args
	return not PurrLowerOrder.names_in(given).has(name) and not ctx._runs_code(given)


## Before a line is lowered: the Spawn it needs there
static func before(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> void:
	for name: String in ctx._spawns:
		var sp: Dictionary = ctx._spawns[name]
		for one: Dictionary in sp.spawns:
			if not sp.made and is_same(one.early, s):
				sp.parent = ""   # (add puts it there)
				sp.goes = ""
				spawn(ctx, name, one, s.line, pad, out)


## The line that adds it. Its Spawn comes after the lines right below that say what it's made with (after), and puts it under what
## it's added to; one the match has by then is put there now. What this line works out runs here, once, and in Godot's order: what
## else it's given (`force_readable_name`, which is the editor's), then what it's called on
static func add(ctx: RefCounted, sp: Dictionary, e: Dictionary, how: String, pad: String, out: Array) -> void:
	var name: String = e.args[0].id
	ctx._done_only(e.args.slice(1), e.line)
	var to: Array = ctx._added_under(e, how, sp.cls)
	var above: String = to[0]
	sp.goes = to[2]
	var began := out.size()
	var says := func(text: String) -> void: out.append({"text": pad + text, "line": e.line})
	var said: String = to[1].replace("%", "%%")   # (as `goes` has it, a format)
	var keeps: bool = said != "" and to[2].contains(said)
	if e.callee.k == "attr" and ctx._runs_code(e.callee.obj) and to[1] != "" and (above == "" or keeps or not sp.made):
		says.call("%s = %s;" % ["_" if above == "" and not keeps else "var %s__above" % name, to[1]])
		above = above.replace(to[1], name + "__above")
		sp.goes = to[2].replace(said, name + "__above")
	if sp.maybe.any(func(one: Dictionary) -> bool: return is_same(one, e)):
		says.call("if (%s == default)" % sp.ent)
		says.call("{")
		sp.parent = above
		spawn(ctx, name, {"kept": true}, e.line, pad + "    ", out)
		says.call("}")
		says.call("else")
		says.call("{")
		says.call("    Debug.Log(\"Error: `%s` of %s adds a node that is in the scene already. It stays where it is\");" % [text(e).c_escape(), ctx._scope_cls()])
		says.call("}")
	elif not sp.made:
		sp.parent = above
		ctx.because(ctx.IN_ITS_SPAWN)
	else:
		_goes(ctx, sp, above, says)
		if out.size() == began:   # (it stands in the world, where its Spawn put it)
			ctx.because(ctx.IN_ITS_SPAWN)
	sp.done = true
	sp.added = true


# The lines that put a node just made under another, as Godot has it in its tree (a body is where that has it), or in the scene
# the line names: `above` and `sp.goes` are PurrLowerCtx._added_under's
static func _goes(ctx: RefCounted, sp: Dictionary, above: String, says: Callable) -> void:
	if above != "":
		ctx.needs.world = 2
	if above.begins_with("world.Parent("):   # (`add_sibling`)
		says.call("Godot.PutBeside(world, %s, %s);" % [sp.ent, above.trim_prefix("world.Parent(").trim_suffix(")")])
	elif above.begins_with("Godot.AboveOwner("):   # (`owner.add_sibling`)
		says.call("Godot.PutBesideOwner(world, %s, %s);" % [sp.ent, above.trim_prefix("Godot.AboveOwner(world, ").trim_suffix(")")])
	elif above.begins_with("Godot.OwnerOf("):
		says.call("Godot.PutOwned(world, %s, %s);" % [sp.ent, above.trim_prefix("Godot.OwnerOf(world, ").trim_suffix(")")])
	elif above != "":
		says.call("Godot.PutUnder(world, %s, %s);" % [sp.ent, above])
	if sp.goes != "":
		says.call(sp.goes % sp.ent)


## Whether these lines may change what `node` (an expression) comes to
static func changes(ctx: RefCounted, lines: Array, node: Dictionary) -> bool:
	if ctx._runs_code(lines):
		return true
	var names: Dictionary = PurrLowerOrder.names_in(node)
	for s: Dictionary in ctx._all_stmts(lines).map(func(pair: Array) -> Dictionary: return pair[0]):
		var place: Dictionary = s.target if s.k == "assign" else {}
		while not place.is_empty():
			if place.k in ["name", "attr"] and names.has(place.id if place.k == "name" else place.name):
				return true
			place = place.obj if place.k in ["attr", "index"] else place.e if place.k == "paren" else {}
	return PurrLower._assigned(lines).keys().any(func(n: String) -> bool: return names.has(n))


## After a line is lowered: the Spawn that takes what it said
static func after(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> void:
	for name: String in ctx._spawns:
		var sp: Dictionary = ctx._spawns[name]
		for one: Dictionary in sp.spawns:
			if sp.done and not sp.made and is_same(one.until, s):
				spawn(ctx, name, one, one.add.line, pad, out)


## A block is over, and the names of the scenes it instantiates with it: the next one's `for b in ...` is another node.
## A scene a line of the block added, with no Spawn written, would be lost without a word (PurrLowerCtx.LOST)
static func over(ctx: RefCounted, stmts: Array, pad: String, out: Array) -> void:
	for name: String in ctx._spawns:
		var sp: Dictionary = ctx._spawns[name]
		for s: Dictionary in stmts:
			if sp.done and not sp.made and not ctx.planning and not adds(s, name).is_empty():
				out.append({"text": pad + ctx.LOST, "line": s.line})
	for s: Dictionary in stmts:
		var sp: Dictionary = ctx._spawns.get(s.name, {}) if s.k == "var" else {}
		if sp.is_empty() or sp.line != s.line or sp.col != s.col:
			continue
		if not sp.has("added"):
			ctx.err(sp, "PGD0061", "`%s` was never added. Use `add_child(%s)` or `add_sibling`." % [s.name, s.name])
		ctx._spawns.erase(s.name)
		ctx.locals.erase(s.name)
		ctx.renamed.erase(s.name)


static func _how(add: Dictionary) -> String:
	return add.callee.id if add.callee.k == "name" else add.callee.name


## The Spawn of `name`, with what the lines so far gave it. From here on it's a node as any other
static func spawn(ctx: RefCounted, name: String, one: Dictionary, line: int, pad: String, out: Array) -> void:
	var sp: Dictionary = ctx._spawns[name]
	var parent: String = sp.parent
	# Owned where a give_ownership before it ran, which a branch may not have (`b__owned`)
	var given: String = "GodotScenes.Spawn%s(%s, %s, %s, %s, %s, %s%s%s)" % [sp.cls, sp.scene, sp.position, sp.rotation, name,
		name + "__owned" if sp.owner != "" else "false", sp.owner if sp.owner != "" else "default",
		", " + sp.get("angles", "default") if ctx.lower.made_angles(sp.cls) else "", ", %s__given" % name if sp.gives else ""]
	var says := func(text: String) -> void: out.append({"text": pad + text, "line": line})
	if sp.outer:
		says.call("%s = Entity<%s>(%s);" % [sp.ent, sp.cls, given])
	elif one.kept:
		says.call("%s %s = Entity<%s>(%s);" % ["mut Entity<%s>" % sp.cls if ctx.assigned.has(name) else "var", sp.ent, sp.cls, given])
	elif sp.needs_ent or parent != "" or sp.goes != "":
		says.call("var %s = %s;" % [sp.ent, given])
	else:
		says.call(given + ";")
	_goes(ctx, sp, parent, says)   # under the node it was added to, its place local to that node's, as Godot's
	if sp.get("mode", "") != "":
		says.call("if (%s >= 0) { %s.Add(Godot.ProcessMode { process_mode = %s }); %s.Send(Godot.ProcessChanged { of = %s }); }" % [sp.mode, sp.ent, sp.mode, sp.ent, sp.ent])
	if sp.get("group_var", "") != "":
		says.call("if (%sed) %s.PatchVisibility(Visibility { group = %s });" % [sp.group_var, sp.ent, sp.group_var])
	if sp.viewer != "":
		says.call("if (%sed) %s.Add(%s);" % [sp.viewer, sp.ent, sp.viewer])
	sp.made = true
	ctx.locals[name] = "Entity:" + sp.cls
	ctx.renamed[name] = sp.ent


## What is known of the scenes being made as a branch begins, so that the next one begins with it too:
## {name: [made, done, its type, its entity]}
static func state(ctx: RefCounted) -> Dictionary:
	var out := {}
	for name: String in ctx._spawns:
		out[name] = [ctx._spawns[name].made, ctx._spawns[name].done, ctx.locals.get(name), ctx.renamed.get(name)]
	return out


# One that is in the match, or is taken to be after an error that says how to add it
static func _there(ctx: RefCounted, name: String) -> void:
	ctx._spawns[name].added = true
	begin(ctx, {name: [true, true, "Entity:" + ctx._spawns[name].cls, ctx._spawns[name].ent]})


static func begin(ctx: RefCounted, was: Dictionary) -> void:
	for name: String in was:
		ctx._spawns[name].made = was[name][0]
		ctx._spawns[name].done = was[name][1]
		ctx.locals[name] = was[name][2]
		if was[name][3] == null:
			ctx.renamed.erase(name)
		else:
			ctx.renamed[name] = was[name][3]


## After `s`, a line with blocks: a scene is as it was before it, or added where a way that goes on from here did
static func end(ctx: RefCounted, was: Dictionary, s: Dictionary) -> void:
	begin(ctx, was)
	for name: String in was:
		if ways([s], name).on & ADDED:
			_there(ctx, name)


## `b.global_position = at` of one that isn't added yet: its own place, as Godot has it out of the tree
static func out_of_tree(ctx: RefCounted, s: Dictionary) -> Dictionary:
	for name: String in ctx._spawns:
		if ctx._spawns[name].made and not ctx._spawns[name].done and PurrLowerOrder.names_in(s).has(name) and adds(s, name).is_empty():
			s = _own_place(s, name)
	return s


static func _own_place(node: Variant, name: String) -> Variant:
	if node is Array:
		return node.map(func(part: Variant) -> Variant: return _own_place(part, name))
	if not node is Dictionary:
		return node
	var out := {}
	for key in node:
		out[key] = _own_place(node[key], name) if node[key] is Array or node[key] is Dictionary else node[key]
	if out.get("k", "") == "attr" and _is(out.obj, name) and out.name in PLACES:
		out.name = out.name.trim_prefix("global_")
	return out
