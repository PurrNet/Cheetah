## A StaticBody's or an AnimatableBody's Constant Linear Velocity and Constant Angular Velocity in the match, as its scene has
## them and as simulated code reads and sets them: `constant_linear_velocity = Vector3(2, 0, 0)`, `belt.constant_linear_velocity.x = 2`.
## What's on it is carried as by one that goes so fast, and it stays where it is (Belt in packages/box3d and box2d). `ctx` is a
## PurrLowerCtx, which isn't named, as a cycle of names leaks the scripts at exit
@tool
class_name PurrLowerBelt
extends RefCounted

const BODIES := ["StaticBody3D", "AnimatableBody3D", "SimulatedAnimatableBody3D", "StaticBody2D", "AnimatableBody2D", "SimulatedAnimatableBody2D"]
const FIELDS := {"constant_linear_velocity": "velocity", "constant_angular_velocity": "spin"}


## What the scene says of a body, for its description (PurrBuild._body, PurrBuild2D._body)
static func of(node: Node) -> Dictionary:
	return {"velocity": node.constant_linear_velocity, "spin": node.constant_angular_velocity}


## Whether what a scene says goes at all
static func goes(belt: Dictionary) -> bool:
	return belt.velocity.length_squared() > 0.0 or (belt.spin != 0.0 if belt.spin is float else belt.spin.length_squared() > 0.0)


## A body's Belt, one of its entity's components: none for one that has no speed, where no code sets one
static func components(body: Dictionary, box: String, asked := false) -> Array:
	if not body.has("belt"):
		return []
	var says := PackedStringArray()
	if goes(body.belt):
		says = ["velocity = " + _number(body.belt.velocity), "spin = " + _number(body.belt.spin)]
	elif not asked:
		return []
	return ["%s.Belt { %s }" % [box, ", ".join(says)] if not says.is_empty() else box + ".Belt"]


static func _number(v: Variant) -> String:
	return PurrLower._float3(v) if v is Vector3 else PurrLower._float2(v) if v is Vector2 else PurrLower._float(v)


## Whether `type` ("Entity:Belt") is such a body's, one with no script too
static func is_belt(ctx: RefCounted, type: String) -> bool:
	if not type.begins_with("Entity:"):
		return false
	var cls := type.substr(7)
	return cls in BODIES or ctx.lower._classes.get(cls, {}).get("base", "") in BODIES


## One of the two read, `o` the node as [text, type]: [] for any other name, and for a node that has none
static func read(ctx: RefCounted, e: Dictionary, o: Array, name: String, target := false) -> Array:
	if not FIELDS.has(name) or not is_belt(ctx, o[1]):
		return []
	if target:
		ctx.err(e, "PGD0090", "Set `%s` on a line of its own: `%s = ...`." % [name, name])
		return ["", ""]
	ctx.needs.world = maxi(ctx.needs.world, 1)
	return ["world.Get<%s.Belt>(%s).%s" % [ctx.lower.box(), o[0], FIELDS[name]], _type(ctx, name)]


## ...and its own, by its name alone
static func read_own(ctx: RefCounted, e: Dictionary, name: String, target := false) -> Array:
	return read(ctx, e, [ctx.me(), "Entity:" + ctx.info.get("name", "")], name, target) if FIELDS.has(name) and not ctx.info.is_empty() else []


static func _type(ctx: RefCounted, name: String) -> String:
	return "Vector3" if not ctx.lower.flat else "Vector2" if name == "constant_linear_velocity" else "float"


## `belt.constant_linear_velocity = v`, or one axis of it: its line goes in `out`. False, with nothing said, for any other
## assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var part := ""
	if t.k == "attr" and t.name in ["x", "y", "z"]:
		part = "." + t.name
		t = t.obj
	if t.k == "name" and FIELDS.has(t.id) and not ctx.locals.has(t.id):
		return _put(ctx, [ctx.me(), "Entity:" + ctx.info.get("name", "")], t.id, part, s.op, s.value, pad, s.line, out)
	if t.k != "attr" or not FIELDS.has(t.name) or t.obj.k == "name" and ctx._spawns.has(t.obj.id) and not ctx._spawns[t.obj.id].made:
		return false
	var its := _node(ctx, t.obj)
	return its[0] == "" or _put(ctx, its, t.name, part, s.op, s.value, pad, s.line, out)


## `belt.set_deferred("constant_linear_velocity", v)`, the same as the assignment: the match's step is after the code either way
static func stated(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var e: Dictionary = s.e
	if e.k != "call" or e.args.size() != 2 or e.args[0].k != "str" or not FIELDS.has(e.args[0].text):
		return false
	var its := []
	if PurrLowerOrder.own_name(e.callee) == "set_deferred":
		its = [ctx.me(), "Entity:" + ctx.info.get("name", "")]
	elif e.callee.k == "attr" and e.callee.name == "set_deferred":
		its = _node(ctx, e.callee.obj)
		if its[0] == "":
			return true
	else:
		return false
	return _put(ctx, its, e.args[0].text, "", "=", e.args[1], pad, s.line, out)


# The node `e` is, as [text, type]: a system's own too, by the body its parameter asks for
static func _node(ctx: RefCounted, e: Dictionary) -> Array:
	if e.k == "name" and ctx.sys_params.has(e.id):
		return of_system(ctx, e.id)
	return ctx.expr(e)


static func of_system(ctx: RefCounted, param: String) -> Array:
	var its: Dictionary = ctx.sys_params[param]
	return [ctx.me(), "Entity:" + (its.cls if its.get("cls", "") != "" else str(its.get("base", "")))]


# Its line, `its` the node as [text, type]. False for a node that has none
static func _put(ctx: RefCounted, its: Array, name: String, part: String, op: String, value: Dictionary, pad: String, line: int, out: Array) -> bool:
	if not is_belt(ctx, its[1]):
		return false
	var v: Array = ctx.expr(value)
	if v[0] == "":
		return true
	ctx.needs.world = 2
	ctx.lower.belts = true
	out.append({"text": pad + ctx._edited(ctx.lower.box() + ".Belt", its[0], "edited.%s%s %s %%s;" % [FIELDS[name], part, op], [v[0]]), "line": line})
	return true
