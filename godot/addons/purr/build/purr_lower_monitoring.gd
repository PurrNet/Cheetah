## An Area's `monitoring` in the match, as its scene has it and as simulated code sets it: `monitoring = false`,
## `trap.set_deferred("monitoring", true)`. While it's off nothing comes into the Area, and what was in it leaves, as in Godot:
## its filter has no mask, and its own is kept (Godot.Layers.deaf in packages/godot/filters.purr, for C# too). `ctx` is a
## PurrLowerCtx, which isn't named, as a cycle of names leaks the scripts at exit
@tool
class_name PurrLowerMonitoring
extends RefCounted

const AREAS := ["Area3D", "Area2D", "SimulatedArea3D", "SimulatedArea2D"]


## Whether `type` ("Entity:RigTrap") is an Area's, one with no script too
static func is_area(ctx: RefCounted, type: String) -> bool:
	if not type.begins_with("Entity:"):
		return false
	var cls := type.substr(7)
	return cls in AREAS or ctx.lower._classes.get(cls, {}).get("base", "") in AREAS


static func _own(ctx: RefCounted) -> bool:
	return not ctx.info.is_empty() and ctx.info.get("base", "") in AREAS


## An Area's `monitoring` read, `o` the node as [text, type]: [] for any other name, and for a node that isn't one
static func read(ctx: RefCounted, e: Dictionary, o: Array, name: String, target := false) -> Array:
	if name != "monitoring" or not is_area(ctx, o[1]):
		return []
	if target:
		return _whole(ctx, e)
	ctx.needs.world = maxi(ctx.needs.world, 1)
	ctx.lower._helpers_used["Layers"] = true
	return ["Godot.Monitoring(world, %s)" % o[0], "bool"]


## ...and its own, by its name alone
static func read_own(ctx: RefCounted, e: Dictionary, name: String, target := false) -> Array:
	if name != "monitoring" or not _own(ctx):
		return []
	if target:
		return _whole(ctx, e)
	ctx._layers_read(false)
	return ["!layers.deaf", "bool"]


static func _whole(ctx: RefCounted, e: Dictionary) -> Array:
	ctx.err(e, "PGD0090", "Set `monitoring` whole, on a line of its own: `monitoring = false`.")
	return ["", ""]


## `trap.monitoring = on`: its line goes in `out`. False, with nothing said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	if t.k == "name" and t.id == "monitoring" and not ctx.locals.has(t.id) or t.k == "attr" and t.name == "monitoring" and t.obj.k == "name" and t.obj.id == "self":
		if not _own(ctx):
			return false
		if s.op != "=":
			_whole(ctx, s)
		else:
			_put(ctx, [], s.value, pad, s.line, out)
		return true
	if t.k != "attr" or t.name != "monitoring" or t.obj.k == "name" and ctx._spawns.has(t.obj.id) and not ctx._spawns[t.obj.id].made:
		return false
	var of: Array = ctx.expr(t.obj)
	if of[0] == "":
		return true
	if not is_area(ctx, of[1]):
		return false
	if s.op != "=":
		_whole(ctx, s)
	else:
		_put(ctx, of, s.value, pad, s.line, out)
	return true


## `trap.set_deferred("monitoring", false)`, the same as the assignment: the match's step is after the code either way
static func stated(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var e: Dictionary = s.e
	if e.k != "call" or e.args.size() != 2 or e.args[0].k != "str" or e.args[0].text != "monitoring":
		return false
	if PurrLowerOrder.own_name(e.callee) == "set_deferred":
		if not _own(ctx):
			return false
		_put(ctx, [], e.args[1], pad, s.line, out)
		return true
	if e.callee.k != "attr" or e.callee.name != "set_deferred":
		return false
	var of: Array = ctx.expr(e.callee.obj)
	if of[0] == "":
		return true
	if not is_area(ctx, of[1]):
		return false
	_put(ctx, of, e.args[1], pad, s.line, out)
	return true


# Its line, `of` the node as [text, type] or [] for the code's own
static func _put(ctx: RefCounted, of: Array, value: Dictionary, pad: String, line: int, out: Array) -> void:
	var v: Array = ctx.expr(value)
	if v[0] == "":
		return
	if v[1] != "bool":
		ctx.err(value, "PGD0090", "`monitoring` is a bool. This is %s %s." % ["an" if v[1][0] in "aeiouAEIOU" else "a", v[1]])
		return
	if of.is_empty() or ctx._is_me(of[0]):
		ctx._layers_read(true)
		out.append({"text": "%slayers.deaf = !(%s);" % [pad, v[0]], "line": line})
		out.append({"text": "%sGodot.SetFilter(filter, layers.layer, Godot.Hears(layers), true);" % pad, "line": line})
		return
	ctx.needs.world = 2
	ctx.lower._helpers_used["Layers"] = true
	ctx.lower.layers_of_others = true
	out.append({"text": "%sGodot.SetMonitoring(world, %s, %s);" % [pad, of[0], v[0]], "line": line})
