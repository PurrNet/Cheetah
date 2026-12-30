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
## it's written before, or {}; until: the line it's written after; add: the call that adds it; kept: whether a line after it uses it;
## late: whether what it's added under is worked out after the Spawn}, one for each branch that adds it. `sp.outer`: a line past the block of one uses it
static func plan(ctx: RefCounted, sp: Dictionary, rest: Array, name: String, nested := false) -> void:
	var early := -1
	for i in rest.size():
		var s: Dictionary = rest[i]
		var add := adds(s, name)
		if not add.is_empty():
			var until := i
			if early >= 0 and leaves(rest.slice(early, i)):
				early = -1   # (the line that needs it is said: PurrLowerCtx._name)
			while early < 0 and until + 1 < rest.size() and _only_sets(ctx, sp, rest[until + 1], name):
				until += 1
			sp.spawns.append({"early": rest[early] if early >= 0 else {}, "until": rest[until], "add": add,
				"kept": early >= 0 or PurrLowerOrder.names_in(rest.slice(until + 1)).has(name),
				"late": early >= 0 and not _parent_there(add, rest.slice(early, i))})
			return
		var blocks := blocks_of(s)
		if blocks.any(func(b: Array) -> bool: return adds_in(b, name)):
			for b: Array in blocks:
				plan(ctx, sp, b, name, true)
			sp.outer = sp.outer or PurrLowerOrder.names_in(rest.slice(i + 1)).has(name)
			return
		if early < 0 and not asks(ctx, sp, s, name).is_empty():
			early = i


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


# Whether what a node is added under is what it was before these lines
static func _parent_there(add: Dictionary, lines: Array) -> bool:
	if add.callee.k != "attr":
		return true
	var set_there := {}
	set_there.merge(PurrLower._assigned(lines, set_there))
	return not PurrLowerOrder.names_in(add.callee.obj).keys().any(func(n: String) -> bool: return set_there.has(n))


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
		return {} if _reads(ctx, sp, node.name) else node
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
		return of == "process_mode" or _reads(ctx, sp, of) or not sp.flat and of in ["rotation", "rotation_degrees"] and s.op == "="
	return s.e.k == "call" and s.e.callee.k == "attr" and _is(s.e.callee.obj, name) \
		and s.e.callee.name in ["give_ownership", "remove_ownership", "set_multiplayer_authority"] or _of_world(s.e, name)


static func _reads(ctx: RefCounted, sp: Dictionary, of: String) -> bool:
	return of in ["position", "global_position"] or of in (["rotation", "global_rotation"] if sp.flat else ["quaternion"]) \
		or ctx.lower._classes[sp.cls].fields.has(of)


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
				var from: int = out.size()
				sp.parent = "" if one.late else ctx._added_under(one.add, _how(one.add), sp.cls)
				ctx._put_ahead(out, from, pad)   # (what finds its parent)
				spawn(ctx, name, one, s.line, pad, out)


## The line that adds a node the match has by then, under one that wasn't there to say as it was made
static func added_late(ctx: RefCounted, sp: Dictionary, e: Dictionary, how: String, pad: String, out: Array) -> void:
	if not sp.spawns.any(func(one: Dictionary) -> bool: return one.late and is_same(one.add, e)):
		return
	var parent: String = ctx._added_under(e, how, sp.cls)
	if parent == "" or _said_of_bodies(ctx, e, sp.ent, sp.cls, "Work out what it's added under"):
		return
	out.append({"text": "%s%s.SetParent(%s, false);%s" % [pad, sp.ent, parent, PurrLowerOff.moved(sp.ent)], "line": e.line})


## After a line is lowered: the Spawn that takes what it said
static func after(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> void:
	for name: String in ctx._spawns:
		var sp: Dictionary = ctx._spawns[name]
		for one: Dictionary in sp.spawns:
			if sp.done and not sp.made and is_same(one.until, s):
				spawn(ctx, name, one, one.add.line, pad, out)


## A block is over, and the names of the scenes it instantiates with it: the next one's `for b in ...` is another node. The block
## may not have run, so a name it gave to what it made (`target = b`) names what it did before it. `was`: `just_made` then
static func over(ctx: RefCounted, stmts: Array, was: Dictionary) -> void:
	for s: Dictionary in stmts:
		var sp: Dictionary = ctx._spawns.get(s.name, {}) if s.k == "var" else {}
		if sp.is_empty() or sp.line != s.line or sp.col != s.col:
			continue
		if not sp.done:
			ctx.err(sp, "PGD0061", "`%s` was never added. Use `add_child(%s)` or `add_sibling`." % [s.name, s.name])
		ctx._spawns.erase(s.name)
		ctx.locals.erase(s.name)
		ctx.renamed.erase(s.name)
	for name: String in ctx.just_made.keys():
		if not was.has(name) and not ctx._spawns.values().any(func(sp: Dictionary) -> bool: return sp.ent == name):
			ctx.just_made.erase(name)
	ctx.just_made.merge(was)


static func _how(add: Dictionary) -> String:
	return add.callee.id if add.callee.k == "name" else add.callee.name


## The Spawn of `name`, with what the lines so far gave it. From here on it's a node as any other
static func spawn(ctx: RefCounted, name: String, one: Dictionary, line: int, pad: String, out: Array) -> void:
	var sp: Dictionary = ctx._spawns[name]
	var parent: String = sp.parent
	# Owned where a give_ownership before it ran, which a branch may not have (`b__owned`)
	var given: String = "Godot.Scenes.Spawn%s(%s, %s, %s, %s, %s, %s)" % [sp.cls, sp.scene, sp.position, sp.rotation, name,
		name + "__owned" if sp.owner != "" else "false", sp.owner if sp.owner != "" else "default"]
	if parent != "":   # under the node it was added to, its place local to that node's, as Godot's
		ctx.lower.spawned_under[sp.cls] = true
		ctx.needs.world = maxi(ctx.needs.world, 1)
		given = given.replace("Spawn%s(" % sp.cls, "Spawn%sUnder(%s, " % [sp.cls, parent])
	# Another node, named: where there's none, this line's SetParent says so
	var named: bool = parent != "" and not ctx._is_me(parent) and parent != "world.Parent(%s)" % ctx._own_text()
	var says := func(text: String) -> void: out.append({"text": pad + text, "line": line})
	if sp.outer:
		says.call("%s = Entity<%s>(%s);" % [sp.ent, sp.cls, given])
	elif one.kept:
		says.call("%s %s = Entity<%s>(%s);" % ["mut Entity<%s>" % sp.cls if ctx.assigned.has(name) else "var", sp.ent, sp.cls, given])
	elif sp.needs_ent or named:
		says.call("var %s = %s;" % [sp.ent, given])
	else:
		says.call(given + ";")
	if named:
		says.call("%s.SetParent(%s, false);%s" % [sp.ent, parent, PurrLowerOff.moved(sp.ent)])
	if sp.get("mode", "") != "":
		says.call("if (%s >= 0) { %s.Add(Godot.ProcessMode { process_mode = %s }); %s.Send(Godot.ProcessChanged { of = %s }); }" % [sp.mode, sp.ent, sp.mode, sp.ent, sp.ent])
	if sp.get("group_var", "") != "":
		says.call("if (%sed) %s.PatchVisibility(Visibility { group = %s });" % [sp.group_var, sp.ent, sp.group_var])
	if sp.viewer != "":
		says.call("%s.Add(%s);" % [sp.ent, sp.viewer])
	sp.made = true
	ctx.locals[name] = "Entity:" + sp.cls
	ctx.renamed[name] = sp.ent
	ctx.just_made[sp.ent] = name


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


## A name given what was just made has it too: `target = b`
static func given(ctx: RefCounted, place: String, value: String) -> void:
	if ctx.just_made.has(value):
		ctx.just_made[place] = ctx.just_made[value]
	else:
		ctx.just_made.erase(place)


## The place of a node that was just made, set by a line that isn't one of its spawn's: a RigidBody or a CharacterBody under its
## root was put by the place it was spawned at, and goes its own way from there. Whether it was said
static func placed_late(ctx: RefCounted, at: Dictionary, entity: String, cls: String, what: String) -> bool:
	return what in PLACES and _said_of_bodies(ctx, at, entity, cls, "Set its place")


static func _said_of_bodies(ctx: RefCounted, at: Dictionary, entity: String, cls: String, first: String) -> bool:
	if not ctx.just_made.has(entity) or not ctx.lower._classes.has(cls):
		return false
	for i: int in ctx.lower._scene_info.size():
		var info: Dictionary = ctx.lower._scene_info[i]
		if not ctx.lower._classes.has(info.get("class", "")) or not ctx.lower._classes[info["class"]].chain.has(cls):
			continue
		for n: Dictionary in info.get("nested", []):
			if n.get("body", {}).get("type", "") in ["Dynamic", "Character"]:
				var b: String = ctx.just_made[entity]
				ctx.err(at, "PGD0065", "%s has a body of its own under its root (%s), which is put where `%s` spawns. %s before the first line that uses `%s` as a node of the match%s." % [
					ctx.lower.scenes[i].path, n.path, b, first, b, ", or right after the line that adds it" if first == "Set its place" else ""])
				return true
	return false
