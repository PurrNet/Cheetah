## One collision shape of a body, turned off and on, moved and resized by simulated code: `$CollisionShape3D.disabled = true`,
## `$CollisionShape3D.position.y = 0.5`, `$CollisionShape3D.shape.size = Vector3.ONE`, by a field that holds the node
## (`@onready var door: CollisionShape3D = $Door`) or its Shape (`@onready var box: BoxShape3D = $Door.shape`), and another
## object's by an exported field.
## A shape code names is an entity of its own, a Part of its body, with a Godot.CollisionShape
## (packages/godot/shapes.purr); any other stays its body's. PurrLowerCtx asks here first of what a line reads, sets or
## calls of one; `ctx` is one and `lower` its PurrLower, neither named, as a cycle of names leaks the scripts at exit
@tool
class_name PurrLowerShape
extends RefCounted

## `CollisionShape` is the type of a field the parser makes for a node written where it's used (PurrGDParser.SHAPE_FIELD)
const TYPES := ["CollisionShape3D", "CollisionShape2D", "CollisionPolygon2D", "CollisionShape"]


## A Shape resource's classes, by the kind of one the match can size (Godot.ShapeSize.kind); 0: whichever the node has
const SHAPES := {"Shape3D": 0, "Shape2D": 0, "BoxShape3D": 1, "RectangleShape2D": 1, "SphereShape3D": 2, "CircleShape2D": 2,
	"CapsuleShape3D": 3, "CapsuleShape2D": 3, "CylinderShape3D": 4, "SegmentShape2D": 5}
## A Shape's members: [the kinds that have it, what reads it, what sets it]
const SIZES := {"size": [[1], "SizeOf", "SetShapeSize"], "radius": [[2, 3, 4], "RadiusOf", "SetShapeRadius"],
	"height": [[3, 4], "HeightOf", "SetShapeHeight"], "a": [[5], "EndAOf", "SetShapeEndA"], "b": [[5], "EndBOf", "SetShapeEndB"]}


static func is_shape(type: String) -> bool:
	return type.begins_with("Entity:") and type.substr(7) in TYPES


## Whether a type of the lowering's is a Shape resource, which the match has as the node whose it is
static func is_resource(type: String) -> bool:
	return type.begins_with("Entity:") and SHAPES.has(type.substr(7))


## Whether a field's type holds a shape, or several
static func holds(type: String) -> bool:
	var one := type.trim_prefix("Array[").trim_suffix("]")
	return one in TYPES or SHAPES.has(one)


static func _reads(ctx: RefCounted, how := 1) -> void:
	ctx.needs.world = maxi(ctx.needs.world, how)


static func _unknown(ctx: RefCounted, e: Dictionary, name: String) -> Array:
	ctx.err(e, "PGD0121", "`%s` of a collision shape isn't part of the match: simulated code reads and sets its `disabled`, its `position` and the size of its `shape` (`shape.size`, `shape.radius`, `shape.height`). Set anything else in the scene, or give the body two shapes and swap which one is disabled." % name)
	return ["", ""]


# The type of what a member of a Shape is
static func _value(ctx: RefCounted, name: String) -> String:
	return "float" if name in ["radius", "height"] else "Vector2" if ctx.lower.flat else "Vector3"


# Whether the Shape of a type has the member, saying where it can't
static func _has(ctx: RefCounted, e: Dictionary, type: String, name: String) -> bool:
	var kind: int = SHAPES[type.substr(7)]
	if not SIZES.has(name) or (name in ["a", "b"] and not ctx.lower.flat):
		ctx.err(e, "PGD0121", "`%s` of a %s isn't part of the match: simulated code reads and sets the `size` of a box or a rectangle, the `radius` of a sphere, a circle, a capsule or a cylinder, the `height` of the last two, and a segment's `a` and `b`." % [name, type.substr(7)])
		return false
	if kind != 0 and not kind in SIZES[name][0]:
		ctx.err(e, "PGD0121", "A %s has no `%s`." % [type.substr(7), name])
		return false
	return true


## Whether a game's own code, read from the Purr it became, moves or resizes a shape or asks of one
static func sizes(code: String) -> bool:
	return RegEx.create_from_string("Godot\\.(SetShape|Shape(As|PositionOf)|(Size|Radius|Height|EndA|EndB)Of)\\b|Godot\\.SetShape").search(code) != null


## A shape's member read, `o` the shape as [text, type]: [] for another node's
static func read(ctx: RefCounted, e: Dictionary, o: Array, name: String) -> Array:
	if is_resource(o[1]):
		if not _has(ctx, e, o[1], name):
			return ["", ""]
		_reads(ctx)
		ctx.lower.shapes_sized = true
		return ["Godot.%s(world, %s)" % [SIZES[name][1], o[0]], _value(ctx, name)]
	if not is_shape(o[1]):
		return []
	match name:
		"disabled":
			_reads(ctx)
			return ["world.Get<Godot.CollisionShape>(%s).disabled" % o[0], "bool"]
		"position":
			_reads(ctx)
			ctx.lower.shapes_sized = true
			return ["Godot.ShapePositionOf(world, %s)" % o[0], "Vector2" if ctx.lower.flat else "Vector3"]
		"shape":
			return [o[0], "Entity:Shape2D" if ctx.lower.flat else "Entity:Shape3D"]
	return _unknown(ctx, e, name)


## `shape as BoxShape3D`, null where it's another kind, and `shape is BoxShape3D`: [] for any other class
static func is_as(ctx: RefCounted, l: Array, op: String, cls: String) -> Array:
	if not SHAPES.has(cls) or not is_resource(l[1]):
		return []
	var kind: int = SHAPES[cls]
	if kind != 0:
		_reads(ctx)
		ctx.lower.shapes_sized = true
	if op == "as":
		return [l[0] if kind == 0 else "Godot.ShapeAs(world, %s, %d)" % [l[0], kind], "Entity:" + cls]
	return ["(%s != default)" % (l[0] if kind == 0 else "Godot.ShapeAs(world, %s, %d)" % [l[0], kind]), "bool"]


## A shape's method called where a value is: only `set_deferred` is one's, and it's a statement (stated)
static func call_on(ctx: RefCounted, e: Dictionary, o: Array, name: String) -> Array:
	return _unknown(ctx, e, name + "()") if is_shape(o[1]) or is_resource(o[1]) else []


## `shape.disabled = true`, `shape.position.y = 0.5`, `shape.shape.size *= 0.5`: its line goes in `out`. False, with nothing
## said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var part := ""   # One axis of it
	if t.k == "attr" and t.obj.k == "attr" and _named(ctx, t.obj.obj) != "" and t.obj.name != "shape":   # `door.position.y = 1.0`
		part = t.name
		t = t.obj
	if t.k != "attr":
		return false
	var of := _named(ctx, t.obj)
	if of == "":
		return false
	if is_shape(of) and t.name == "disabled" and part == "":
		if s.op != "=":
			ctx.err(s, "PGD0121", "Set `disabled` whole: `shape.disabled = true`.")
			return true
		_switch(ctx, t.obj, s.value, pad, s.line, out)
		return true
	if is_shape(of) and t.name == "shape":
		ctx.err(t, "PGD0121", "Simulated code can't give a collision shape another `shape`. Set the size of the one it has (`shape.size`, `shape.radius`, `shape.height`), or give the body two shapes and swap which one is disabled.")
		return true
	if is_shape(of) and t.name != "position":
		_unknown(ctx, t, t.name)
		return true
	_give(ctx, t, of, part, s.op, s.value, pad, s.line, out)
	return true


## `shape.set_deferred("disabled", true)`, the same as the assignment: the match's step is after the code either way
static func stated(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var e: Dictionary = s.e
	if e.k != "call" or e.callee.k != "attr" or e.callee.name != "set_deferred":
		return false
	var of := _named(ctx, e.callee.obj)
	if of == "":
		return false
	var name: String = e.args[0].text if e.args.size() == 2 and e.args[0].k == "str" else ""
	if is_shape(of) and name == "disabled":
		_switch(ctx, e.callee.obj, e.args[1], pad, s.line, out)
	elif is_resource(of) and name != "" or name == "position":
		_give(ctx, {"k": "attr", "obj": e.callee.obj, "name": name, "line": e.line, "col": e.col}, of, "", "=", e.args[1], pad, s.line, out)
	else:
		ctx.err(e, "PGD0121", "Simulated code sets only a shape's `disabled` and `position` this way: `set_deferred(\"disabled\", true)`.")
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


# Sets a member of a shape or of its Shape, whole or one axis of it, by any of GDScript's assignments
static func _give(ctx: RefCounted, t: Dictionary, of: String, part: String, op: String, value: Dictionary, pad: String, line: int, out: Array) -> void:
	if is_resource(of) and not _has(ctx, t, of, t.name):
		return
	var o: Array = ctx.expr(t.obj)
	var v: Array = ctx.expr(value)
	if o[0] == "" or v[0] == "":
		return
	var type: String = "Vector2" if t.name == "position" and ctx.lower.flat else "Vector3" if t.name == "position" else _value(ctx, t.name)
	var takes := ["int", "float"] if type == "float" or part != "" else [type]
	if op in ["*=", "/="]:
		takes = ["int", "float", type] if part == "" else takes
	if part != "" and not part in (["x", "y"] if type == "Vector2" else ["x", "y", "z"] if type == "Vector3" else []):
		ctx.err(t, "PGD0121", "`%s` is a %s, which has no `%s`." % [t.name, type, part])
		return
	if not v[1] in takes:
		ctx.err(value, "PGD0121", "`%s` is a %s. This is %s %s." % [t.name + ("." + part if part != "" else ""), "float" if part != "" else type, "an" if v[1][0] in "aeiouAEIOU" else "a", v[1]])
		return
	_reads(ctx, 2)
	ctx.lower.shapes_sized = true
	var read: String = "ShapePositionOf" if t.name == "position" else SIZES[t.name][1]
	var sets: String = "SetShapePosition" if t.name == "position" else SIZES[t.name][2]
	if op == "=" and part == "":
		out.append({"text": "%sGodot.%s(world, %s, %s);" % [pad, sets, o[0], v[0]], "line": line})
		return
	var at := "sized_%d_%d" % [t.line, t.col]
	out.append({"text": "%s{ var %s_of = %s; mut var %s = Godot.%s(world, %s_of); %s%s %s %s; Godot.%s(world, %s_of, %s); }" % [
		pad, at, o[0], at, read, at, at, "." + part if part != "" else "", op, v[0], sets, at, at], "line": line})


# The type of an expression that is a shape or a Shape, asked before anything is written of it; "" for any other
static func _named(ctx: RefCounted, e: Dictionary) -> String:
	while e.k == "paren":
		e = e.e
	if e.k == "binary" and e.op == "as":
		return "Entity:" + e.r.id if e.r.k == "name" and (e.r.id in TYPES or SHAPES.has(e.r.id)) else ""
	if e.k == "attr" and e.name == "shape" and is_shape(_named(ctx, e.obj)):
		return "Entity:Shape2D" if ctx.lower.flat else "Entity:Shape3D"
	var type := ""
	if e.k == "index":
		var list := PurrLowerVehicle._type_of(ctx, e.obj)
		type = list.trim_prefix("Array[").trim_suffix("]") if list.begins_with("Array[") else ""
	else:
		type = PurrLowerVehicle._type_of(ctx, e)
	return type if is_shape(type) or is_resource(type) else ""


## Fills each field that names its shape by where the node is (the parser's `shapes`), and gives each body the shapes code
## can reach: `linked`, so that each is a part of its own, and those off in the scene among them. `nodes`: a scene's, as
## PurrBuild describes them; `file` its path
## `once`: this scene is there once, as the one the match opens is, so a Shape of its own is nobody else's
static func link(lower: RefCounted, nodes: Array, file: String, once := false) -> void:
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
	mark(nodes, wanted, file if once else "")


## Marks the shapes of the paths in `wanted`, and those the match's animations set: `linked`, those off in the scene brought in
## among them. Those whose Shape another node has too, in this scene or an instance of one, have it in `shared`: {resource (its
## number), with (the path of the first of them, where no file's is it)}. `own`: the file of a scene that's there once
static func mark(nodes: Array, wanted: Dictionary, own := "") -> void:
	for n: Dictionary in nodes:
		for s: Dictionary in n.get("body", {}).get("shapes", []) + n.get("body", {}).get("shapes_off", []):
			if s.get("puts", []).any(func(put: Dictionary) -> bool: return put.has("index")):
				wanted[path_of(n, s)] = true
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
	var users := {}   # a Shape: {the paths of the shapes that have it}
	for n: Dictionary in nodes:
		for s: Dictionary in n.get("body", {}).get("shapes", []):
			if s.has("linked") and s.get("sized", {}).has("of"):
				users.get_or_add(s.sized.of, {})[path_of(n, s)] = true
	for n: Dictionary in nodes:
		for s: Dictionary in n.get("body", {}).get("shapes", []):
			if not s.has("linked") or not s.get("sized", {}).has("of"):
				continue
			var its: Dictionary = users[s.sized.of]
			var file: String = s.sized.file
			if its.size() > 1 or (file != "" and (own == "" or file.get_slice("::", 0) != own)):
				s["shared"] = {"resource": file.hash() if file != "" else 0, "with": its.keys()[0]}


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


## The entities of the shapes of `n` that code can reach, [{name, parts (its components), note}, ...]: each a Part of its body,
## which the text here names `body` (a height field the static body it is anyway). The name of each goes in `names` by its
## node's path. `stem` begins their names, and `within` is what a name is said with from elsewhere. `node_of`: the component that
## names a path's node to the runner, or "" for a piece that has none
static func made(lower: RefCounted, n: Dictionary, body: String, names: Dictionary, node_of: Callable, stem: String, within := "") -> Array:
	if not any(n):
		return []
	var out := []
	lower._shapes(n)   # which fills linked_shapes
	var box := "Box2D" if n.get("flat", false) else "Box3D"
	var pieces := {}   # node: [[shape, what it's spawned with]]
	for one: Array in n.get("linked_shapes", []):
		pieces.get_or_add(one[0].node, []).append([one[0], ["%s.Part { of = %s }" % [box, body]] + one[1] + [PurrLowerLayers.part(n.body)] + PurrLowerCarried.sized(lower, n, body)])
	for one: Array in n.get("linked_fields", []):
		pieces.get_or_add(one[0].node, []).append([one[0], [one[1]]])
	for s: Dictionary in n.body.shapes:   # In the scene's order
		if not s.has("linked") or names.has(path_of(n, s)) or not pieces.has(s.node):
			continue
		var its: Array = pieces[s.node]
		var called := "%s%d" % [stem, out.size()]
		names[path_of(n, s)] = within + called
		for i in range(its.size() - 1, -1, -1):   # The last piece first, which the one before it names
			var own := []
			if i == 0:
				own = _said(lower, n, s, names) + [node_of.call(path_of(n, s))]
			elif node_of.call("") != "":
				own = [node_of.call("")]
			if i < its.size() - 1:
				own.append("Godot.ShapePiece { next = %s%s_%d }" % [within, called, i + 1])
			out.append({"name": called if i == 0 else "%s_%d" % [called, i], "parts": its[i][1] + own, "note": path_of(n, s)})
	return out


## The component that says which of its shapes a character moves by, where code can reach them: "" for any other
static func moves_by(n: Dictionary, names: Dictionary) -> String:
	if not any(n) or n.body.type != "Character" or n.get("class", "") == "" and n.get("flat", false):   # (one with no Character)
		return ""
	var by := []
	for s: Dictionary in n.body.shapes:
		if names.has(path_of(n, s)) and not by.has(names[path_of(n, s)]):
			by.append(names[path_of(n, s)])
	return "Godot.MovesBy { shapes = [%s] }" % ", ".join(by)


## Whether a shape may be moved or resized, by the game's code or by an animation
static func sizes_of(lower: RefCounted, s: Dictionary) -> bool:
	return lower.shapes_sized or s.get("puts", []).any(PurrLowerCurves.sizes)


# What the match has of a shape's node: its `disabled`, and in a game whose code moves or resizes one its place and its
# Shape's sizes, with what makes its collider of them (Godot.ShapeSize)
static func _said(lower: RefCounted, n: Dictionary, s: Dictionary, names: Dictionary) -> Array:
	var its := PackedStringArray()
	if s.has("off"):
		its.append("disabled = true")
	if not sizes_of(lower, s) or not s.has("sized"):
		return ["Godot.CollisionShape { %s }" % ", ".join(its)]
	var z: Dictionary = s.sized
	var flat: bool = n.get("flat", false)
	its.append("position = " + (lower._float2(z.position) if flat else lower._float3(z.position)))
	for name: String in SIZES:
		if z.has(name):
			its.append("%s = %s" % [name, lower._float(z[name]) if z[name] is float else lower._float2(z[name]) if flat else lower._float3(z[name])])
	var by := PackedStringArray(["kind = %d" % z.kind])
	if flat:
		var sc: Vector2 = n.get("scale", Vector2.ONE)
		by.append("scale = float3(%s, %s, 1.0)" % [lower._float(sc.x), lower._float(sc.y)])
		by.append_array(["right = " + lower._float2(z.local.x), "down = " + lower._float2(z.local.y),
			"across = " + lower._float2(z.above.x), "along = " + lower._float2(z.above.y)])
	else:
		var sc: Vector3 = n.get("scale", Vector3.ONE)
		by.append_array(["scale = " + lower._float3(sc), "grown = " + lower._float3(sc * (s.get("scale", Vector3.ONE) as Vector3))])
		if z.kind == 4:
			by.append("made = " + lower._float2(Vector2(z.radius, z.height)))
	var out := ["Godot.CollisionShape { %s }" % ", ".join(its), "Godot.ShapeSize { %s }" % ", ".join(by)]
	if s.has("shared"):
		var with: String = names.get(s.shared.with, "") if s.shared.resource == 0 and s.shared.with != path_of(n, s) else ""
		out.append("Godot.SharedSize { resource = %d%s }" % [s.shared.resource if s.shared.resource < 0x80000000 else s.shared.resource - 0x100000000, ", whose = " + with if with != "" else ""])
	return out


## What the match needs of a Shape and of its node to resize it as code says: {position, kind, size, radius, height, a, b (its
## own), of (the Shape, to tell which nodes have the one), file (its file and name there, "" for one of its scene's instance
## alone)}
static func sized(node: Node, shape: Resource) -> Dictionary:
	var out := {"position": node.get("position"), "kind": SHAPES.get(shape.get_class(), 0) if shape != null else 0}
	if shape == null:
		return out
	if out.kind != 0:
		for name: String in SIZES:
			if out.kind in SIZES[name][0]:
				out[name] = shape.get(name)
	out["of"] = shape.get_instance_id()
	out["file"] = "" if shape.resource_local_to_scene else shape.resource_path
	return out
