## One collision shape of a body, turned off and on by simulated code: `$CollisionShape3D.disabled = true`, a field that
## holds the node (`@onready var door: CollisionShape3D = $Door`), and another object's by an exported field.
## A shape code names is an entity of its own, a Part of its body, with a Godot.CollisionShape
## (packages/godot/shapes.purr); any other stays its body's. PurrLowerCtx asks here first of what a line reads, sets or
## calls of one; `ctx` is one and `lower` its PurrLower, neither named, as a cycle of names leaks the scripts at exit
@tool
class_name PurrLowerShape
extends RefCounted

## `CollisionShape` is the type of a field the parser makes for a node written where it's used (PurrGDParser.SHAPE_FIELD)
const TYPES := ["CollisionShape3D", "CollisionShape2D", "CollisionPolygon2D", "CollisionShape"]


static func is_shape(type: String) -> bool:
	return type.begins_with("Entity:") and type.substr(7) in TYPES


## Whether a field's type holds a shape, or several
static func holds(type: String) -> bool:
	return type.trim_prefix("Array[").trim_suffix("]") in TYPES


static func _reads(ctx: RefCounted, how := 1) -> void:
	ctx.needs.world = maxi(ctx.needs.world, how)


static func _unknown(ctx: RefCounted, e: Dictionary, name: String) -> Array:
	ctx.err(e, "PGD0121", "`%s` of a collision shape isn't part of the match: simulated code reads and sets its `disabled`. Set the shape's size and place in the scene, or give the body two shapes and swap which one is disabled." % name)
	return ["", ""]


## A shape's member read, `o` the shape as [text, type]: [] for another node's
static func read(ctx: RefCounted, e: Dictionary, o: Array, name: String) -> Array:
	if not is_shape(o[1]):
		return []
	if name != "disabled":
		return _unknown(ctx, e, name)
	_reads(ctx)
	return ["world.Get<Godot.CollisionShape>(%s).disabled" % o[0], "bool"]


## A shape's method called where a value is: only `set_deferred` is one's, and it's a statement (stated)
static func call_on(ctx: RefCounted, e: Dictionary, o: Array, name: String) -> Array:
	return _unknown(ctx, e, name + "()") if is_shape(o[1]) else []


## `shape.disabled = true`: its line goes in `out`. False, with nothing said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	if t.k == "attr" and t.name != "disabled" and t.obj.k == "attr" and _names_shape(ctx, t.obj.obj):   # `door.position.y = 1.0`
		t = t.obj
	if t.k != "attr" or not _names_shape(ctx, t.obj):
		return false
	if t.name != "disabled":
		_unknown(ctx, t, t.name)
		return true
	if s.op != "=":
		ctx.err(s, "PGD0121", "Set `disabled` whole: `shape.disabled = true`.")
		return true
	_switch(ctx, s.target.obj, s.value, pad, s.line, out)
	return true


## `shape.set_deferred("disabled", true)`, the same as the assignment: the match's step is after the code either way
static func stated(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var e: Dictionary = s.e
	if e.k != "call" or e.callee.k != "attr" or e.callee.name != "set_deferred" or not _names_shape(ctx, e.callee.obj):
		return false
	if e.args.size() != 2 or e.args[0].k != "str" or e.args[0].text != "disabled":
		ctx.err(e, "PGD0121", "Simulated code sets only a shape's `disabled`: `set_deferred(\"disabled\", true)`.")
		return true
	_switch(ctx, e.callee.obj, e.args[1], pad, s.line, out)
	return true


static func _switch(ctx: RefCounted, shape: Dictionary, value: Dictionary, pad: String, line: int, out: Array) -> void:
	var o: Array = ctx.expr(shape)
	var v: Array = ctx.expr(value)
	if o[0] == "" or v[0] == "":
		return
	if v[1] != "bool":
		ctx.err(value, "PGD0121", "`disabled` is a bool. This is %s %s." % ["an" if v[1][0] in "aeiouAEIOU" else "a", v[1]])
		return
	_reads(ctx, 2)
	out.append({"text": "%sGodot.DisableShape(world, %s, %s);" % [pad, o[0], v[0]], "line": line})


# Whether an expression is a shape, asked before anything is written of it
static func _names_shape(ctx: RefCounted, e: Dictionary) -> bool:
	while e.k == "paren":
		e = e.e
	if e.k == "binary" and e.op == "as":
		return e.r.k == "name" and e.r.id in TYPES
	if e.k == "index":
		var list := PurrLowerVehicle._type_of(ctx, e.obj)
		return list.begins_with("Array[") and is_shape(list.trim_prefix("Array[").trim_suffix("]"))
	return is_shape(PurrLowerVehicle._type_of(ctx, e))


## Fills each field that names its shape by where the node is (the parser's `shapes`), and gives each body the shapes code
## can reach: `linked`, so that each is a part of its own, and those off in the scene among them. `nodes`: a scene's, as
## PurrBuild describes them; `file` its path
static func link(lower: RefCounted, nodes: Array, file: String) -> void:
	var at := {}      # a shape node's path: {body (its node), unique}
	for n: Dictionary in nodes:
		for s: Dictionary in n.get("body", {}).get("shapes", []) + n.get("body", {}).get("shapes_off", []):
			if s.has("node"):
				at[path_of(n, s)] = {"body": n, "unique": s.get("unique", false)}
	for n: Dictionary in nodes:
		for holder: Dictionary in [n] + n.get("components", []):
			for c: String in lower._classes.get(holder.get("class", ""), {}).get("chain", []):
				var fields: Dictionary = lower._classes[c].fields
				for name: String in fields:
					if fields[name].has("shapes"):
						_fill(lower, at, holder, fields[name], name, c, file)
	var wanted := {}
	for n: Dictionary in nodes:
		for path: String in lower._linked(n):
			wanted[path] = true
	mark(nodes, wanted)


## Marks the shapes of the paths in `wanted`: `linked`, those off in the scene brought in among them
static func mark(nodes: Array, wanted: Dictionary) -> void:
	for n: Dictionary in nodes:
		var body: Dictionary = n.get("body", {})
		if body.is_empty():
			continue
		var on: Array = body.get("shapes", [])
		var off: Array = body.get("shapes_off", [])
		var reached := func(s: Dictionary) -> bool: return s.has("node") and wanted.has(path_of(n, s))
		if not on.any(reached) and not off.any(reached):
			continue
		for s: Dictionary in on:
			# A character moves by one of its shapes, so where code reaches one of them it's told of each
			if reached.call(s) or body.type == "Character":
				s["linked"] = true
		for s: Dictionary in off:
			if reached.call(s) and not s.has("linked"):
				s.merge({"linked": true, "off": true})
				on.append(s)
		on.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.at < b.at)


## The path in the scene of the node a shape is
static func path_of(n: Dictionary, shape: Dictionary) -> String:
	return shape.node if n.get("path", ".") == "." else n.path + "/" + shape.node


static func _fill(lower: RefCounted, at: Dictionary, holder: Dictionary, field: Dictionary, name: String, cls: String, file: String) -> void:
	var found := []
	for path: String in field.shapes:
		var to := ""
		if path.begins_with("%"):
			for p: String in at:   # The scene's own first, a unique name being unique in the scene it was saved in
				if at[p].unique and p.get_file() == path.substr(1):
					to = p if to == "" or p.begins_with(holder.path + "/") else to
		else:
			to = (holder.get("path", ".") + "/" + path).simplify_path().trim_prefix("./")
		if not at.has(to):
			var was: String = lower._file
			lower._file = lower._classes[cls].file
			lower._error(field.line, field.col, "PGD0121", not_found(at.keys(), holder.get("path", "."), path if path.begins_with("%") else "$" + path, file))
			lower._file = was
			return
		found.append(to)
	if not holder.has("links"):
		holder["links"] = {}
	holder.links[name] = found if field.type.begins_with("Array") else found[0]


const NEEDS := "It needs a CollisionShape3D, CollisionShape2D or CollisionPolygon2D with its shape set, right under a physics body."


## What's said of a path that names no shape of `there`, the scene's
static func not_found(there: Array, from: String, asked: String, file: String) -> String:
	return "`%s` names no collision shape in %s from %s. %s" % [asked, file, "its root" if from == "." else from,
		NEEDS if there.is_empty()
		else "The scene's shapes are %s. Name one by its path from there." % ", ".join(PackedStringArray(there))]


## The paths of the shapes of these nodes' bodies, those off in the scene too
static func paths(nodes: Array) -> Dictionary:
	var there := {}
	for n: Dictionary in nodes:
		for s: Dictionary in n.body.get("shapes", []) + n.body.get("shapes_off", []):
			if s.has("node"):
				there[path_of(n, s)] = true
	return there


## Whether a body has a shape code can reach
static func any(n: Dictionary) -> bool:
	return n.get("body", {}).get("shapes", []).any(func(s: Dictionary) -> bool: return s.has("linked"))


## The lines that spawn the shapes of `n` that code can reach, once its body is there as `body`: each a Part of it (a
## height field the static body it is anyway) whose variable goes in `names` by its node's path. `node_of`: the
## component that names a path's node to the runner, or "" for a piece that has none
static func spawns(lower: RefCounted, n: Dictionary, body: String, names: Dictionary, node_of: Callable) -> Array:
	if not any(n):
		return []
	var out := []
	lower._shapes(n)   # which fills linked_shapes
	var box := "Box2D" if n.get("flat", false) else "Box3D"
	var pieces := {}   # node: [[shape, what it's spawned with]]
	for one: Array in n.get("linked_shapes", []):
		pieces.get_or_add(one[0].node, []).append([one[0], ", ".join(["%s.Part { of = %s }" % [box, body]] + one[1] + [PurrLowerLayers.part(n.body)] + PurrLowerCarried.sized(lower, n, body))])
	for one: Array in n.get("linked_fields", []):
		pieces.get_or_add(one[0].node, []).append(one)
	for s: Dictionary in n.body.shapes:   # In the scene's order
		if not s.has("linked") or names.has(path_of(n, s)) or not pieces.has(s.node):
			continue
		var its: Array = pieces[s.node]
		var called := "%s_shape_%d" % [body, out.size()]
		names[path_of(n, s)] = called
		for i in range(its.size() - 1, -1, -1):   # The last piece first, which the one before it names
			var own := []
			if i == 0:
				own = ["Godot.CollisionShape { %s }" % ("disabled = true" if s.has("off") else ""), node_of.call(path_of(n, s))]
			elif node_of.call("") != "":
				own = [node_of.call("")]
			if i < its.size() - 1:
				own.append("Godot.ShapePiece { next = %s_%d }" % [called, i + 1])
			out.append("var %s = Spawn(%s); // %s" % [called if i == 0 else "%s_%d" % [called, i], ", ".join([its[i][1]] + own), path_of(n, s)])
	if n.body.type == "Character" and (n.get("class", "") != "" or not n.get("flat", false)):   # as it has a Character
		var by := []
		for s: Dictionary in n.body.shapes:
			if names.has(path_of(n, s)) and not by.has(names[path_of(n, s)]):
				by.append(names[path_of(n, s)])
		out.append("%s.Add(Godot.MovesBy { shapes = [%s] });" % [body, ", ".join(by)])
	return out
