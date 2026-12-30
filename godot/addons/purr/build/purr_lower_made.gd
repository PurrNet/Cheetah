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
const PLACES := ["position", "global_position", "rotation", "global_rotation", "rotation_degrees", "global_rotation_degrees",
	"quaternion", "basis", "global_basis", "transform", "global_transform", "translate", "global_translate", "translate_object_local",
	"rotate", "rotate_x", "rotate_y", "rotate_z", "rotate_object_local", "look_at", "look_at_from_position"]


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
		if not add.is_empty():
			var until := i
			if early >= 0 and leaves(rest.slice(early, i)):
				early = -1   # (the line that needs it is said: PurrLowerCtx._name)
				sp.asked.append(asked)
			while early < 0 and until + 1 < rest.size() and _only_sets(ctx, sp, rest[until + 1], name):
				until += 1
			sp.spawns.append({"early": rest[early] if early >= 0 else {}, "until": rest[until], "add": add,
				"kept": early >= 0 or PurrLowerOrder.names_in(rest.slice(until + 1)).has(name)})
			return
		var blocks := blocks_of(s)
		if blocks.any(func(b: Array) -> bool: return adds_in(b, name)):
			if early >= 0:
				sp.asked.append(asked)
			var here: Dictionary = sp.given.duplicate()
			for b: Array in blocks:
				plan(ctx, sp, b, name, here)
			sp.outer = sp.outer or PurrLowerOrder.names_in(rest.slice(i + 1)).has(name)
			return
		if early < 0:
			asked = asks(ctx, sp, s, name)
			if not asked.is_empty():
				early = i
			elif s.k == "assign" and s.op == "=" and s.target.k == "attr" and _is(s.target.obj, name):
				sp.given[s.target.name] = true


## Whether line `i` of `stmts` (each line and those in its blocks, in order) comes before the last Spawn of the plan, or into it
static func with_spawn(sp: Dictionary, stmts: Array, i: int) -> bool:
	return stmts.slice(i).any(func(s: Dictionary) -> bool:
		return sp.spawns.any(func(one: Dictionary) -> bool: return is_same(s, one.until if one.early.is_empty() else one.early)))


## The blocks right in a statement: an `if`'s branches, a loop's body
static func blocks_of(s: Dictionary) -> Array:
	match s.k:
		"if":
			return s.branches.map(func(b: Array) -> Array: return b[1]) + ([s.else_body] if s.else_body != null else [])
		"while", "for", "for_place":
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
			or blocks_of(s).any(func(b: Array) -> bool: return leaves(b, looped or s.k in ["while", "for", "for_place"])))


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
				spawn(ctx, name, one, s.line, pad, out)


## The line that adds it. Its Spawn comes after the lines right below that say what it's made with (after), and puts it under what
## it's added to; one the match has by then is put there now. What this line works out runs here, once, and in Godot's order
static func add(ctx: RefCounted, sp: Dictionary, e: Dictionary, how: String, pad: String, out: Array) -> void:
	var name: String = e.args[0].id
	var to: Array = ctx._added_under(e, how, sp.cls)
	var above: String = to[0]
	var says := func(text: String) -> void: out.append({"text": pad + text, "line": e.line})
	if e.callee.k == "attr" and ctx._runs_code(e.callee.obj) and to[1] != "" and (above == "" or not sp.made or ctx._runs_code(e.args.slice(1))):
		says.call("%s = %s;" % ["_" if above == "" else "var %s__above" % name, to[1]])
		above = above.replace(to[1], name + "__above")
	for arg: Dictionary in e.args.slice(1).filter(ctx._runs_code):
		says.call("_ = %s;" % ctx.expr(arg)[0])
	if not sp.made:
		sp.parent = above
	elif above != "":
		says.call(_put_under(ctx, sp.ent, above))
	sp.done = true


# The line that puts a node just made under another, as Godot has it in its tree: a body is where that has it
static func _put_under(ctx: RefCounted, node: String, above: String) -> String:
	ctx.needs.world = 2
	if above.begins_with("world.Parent("):   # (PurrLowerCtx._added_under: `add_sibling`)
		return "Godot.PutBeside(world, %s, %s);" % [node, above.trim_prefix("world.Parent(").trim_suffix(")")]
	return "Godot.PutUnder(world, %s, %s);" % [node, above]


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


## A block is over, and the names of the scenes it instantiates with it: the next one's `for b in ...` is another node
static func over(ctx: RefCounted, stmts: Array) -> void:
	for s: Dictionary in stmts:
		var sp: Dictionary = ctx._spawns.get(s.name, {}) if s.k == "var" else {}
		if sp.is_empty() or sp.line != s.line or sp.col != s.col:
			continue
		if not sp.done:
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
	var given: String = "GodotScenes.Spawn%s(%s, %s, %s, %s, %s, %s%s)" % [sp.cls, sp.scene, sp.position, sp.rotation, name,
		name + "__owned" if sp.owner != "" else "false", sp.owner if sp.owner != "" else "default", ", %s__given" % name if sp.gives else ""]
	var says := func(text: String) -> void: out.append({"text": pad + text, "line": line})
	if sp.outer:
		says.call("%s = Entity<%s>(%s);" % [sp.ent, sp.cls, given])
	elif one.kept:
		says.call("%s %s = Entity<%s>(%s);" % ["mut Entity<%s>" % sp.cls if ctx.assigned.has(name) else "var", sp.ent, sp.cls, given])
	elif sp.needs_ent or parent != "":
		says.call("var %s = %s;" % [sp.ent, given])
	else:
		says.call(given + ";")
	if parent != "":   # under the node it was added to, its place local to that node's, as Godot's
		says.call(_put_under(ctx, sp.ent, parent))
	if sp.get("mode", "") != "":
		says.call("if (%s >= 0) { %s.Add(Godot.ProcessMode { process_mode = %s }); %s.Send(Godot.ProcessChanged { of = %s }); }" % [sp.mode, sp.ent, sp.mode, sp.ent, sp.ent])
	if sp.get("group_var", "") != "":
		says.call("if (%sed) %s.PatchVisibility(Visibility { group = %s });" % [sp.group_var, sp.ent, sp.group_var])
	if sp.viewer != "":
		says.call("%s.Add(%s);" % [sp.ent, sp.viewer])
	sp.made = true
	ctx.locals[name] = "Entity:" + sp.cls
	ctx.renamed[name] = sp.ent


## What is known of the scenes being made as a branch begins, so that the next one begins with it too, and with what each
## branch ended with once they are over: {name: [made, done, its type, its entity]}
static func state(ctx: RefCounted) -> Dictionary:
	var out := {}
	for name: String in ctx._spawns:
		out[name] = [ctx._spawns[name].made, ctx._spawns[name].done, ctx.locals.get(name), ctx.renamed.get(name)]
	return out


static func begin(ctx: RefCounted, was: Dictionary) -> void:
	for name: String in was:
		ctx._spawns[name].made = was[name][0]
		ctx._spawns[name].done = was[name][1]
		ctx.locals[name] = was[name][2]
		if was[name][3] == null:
			ctx.renamed.erase(name)
		else:
			ctx.renamed[name] = was[name][3]


static func end(ctx: RefCounted, was: Dictionary, branches: Array) -> void:
	begin(ctx, was)
	for each: Dictionary in branches:
		for name: String in was:
			if each.has(name) and (each[name][0] and not ctx._spawns[name].made or each[name][1] and not ctx._spawns[name].done):
				begin(ctx, {name: each[name]})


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
