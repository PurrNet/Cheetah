## A PurrNavigationAgent3D that simulated code asks the way: `@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D`,
## or an `agent: PurrNavigationAgent3D` parameter of a static function. It is the match's Navigation.Follower
## (packages/navigation/follower.purr) of the node it's under, which looks from where that node is as code has it.
## PurrLowerCtx asks here of what a line reads, sets or calls of one; `ctx` is one and `lower` its PurrLower, neither named,
## as a cycle of names leaks the scripts at exit
@tool
class_name PurrLowerAgent
extends RefCounted

const TYPE := "PurrNavigationAgent3D"
const CODE := "PGD0206"

## The class's own, as its functions are given it: a name no field or local of a game's is likely to have
const OWN := "pathAgent"

## What code reads and sets of one: [the component's field, its type]
const SETTINGS := {"path_desired_distance": ["pathDesired", "float"], "target_desired_distance": ["targetDesired", "float"],
	"path_max_distance": ["maxDistance", "float"], "path_height_offset": ["heightOffset", "float"],
	"navigation_layers": ["way.mask", "int"], "target_position": ["way.destination", "Vector3"]}

## What it says as it's asked, which looks for the way first: [the package's, its type]
const ASKS := {"get_next_path_position": ["NextPlace", "Vector3"], "is_navigation_finished": ["Finished", "bool"],
	"is_target_reachable": ["Reachable", "bool"], "get_final_position": ["LastPlace", "Vector3"],
	"get_current_navigation_path": ["PathOf", "Array[Vector3]"], "get_current_navigation_path_index": ["CornerOf", "int"]}

## Its signals: the match's event that each is, and what that carries, by GDScript's types
const SIGNALS := {"path_changed": ["Navigation.PathChanged", {}], "waypoint_reached": ["Navigation.WaypointReached", {"position": "Vector3"}],
	"target_reached": ["Navigation.TargetReached", {}], "navigation_finished": ["Navigation.PathFinished", {}]}

const HAS := "Simulated code can set `target_position`, `path_desired_distance`, `target_desired_distance`, `path_max_distance`, " \
	+ "`path_height_offset` and `navigation_layers`, and call `get_next_path_position()`, `is_navigation_finished()`, `is_target_reached()`, " \
	+ "`is_target_reachable()`, `distance_to_target()`, `get_final_position()`, `get_current_navigation_path()` and `get_current_navigation_path_index()`."

## Godot's of avoiding other agents, which the match's don't
const AVOIDS: Array[String] = ["avoidance_enabled", "velocity", "max_speed", "radius", "height", "neighbor_distance", "max_neighbors",
	"time_horizon_agents", "time_horizon_obstacles", "avoidance_layers", "avoidance_mask", "avoidance_priority", "use_3d_avoidance",
	"keep_y_velocity", "set_velocity_forced", "set_velocity", "velocity_computed", "get_avoidance_layer_value", "set_avoidance_layer_value",
	"get_avoidance_mask_value", "set_avoidance_mask_value"]


## What code is told that names one of Godot's own navigation classes, `written`: the match's words for it. "" for any other
static func godots(written: String) -> String:
	var its := RegEx.create_from_string("(?<![.\\w])Navigation(Agent|Server|Region|Obstacle|Link|Path)\\w*").search(written)
	if its == null:
		return ""
	var name := its.get_string()
	return "Simulated code can't use Godot's own navigation (`%s`), which every machine would work out differently. " % name \
		+ ("The match's is 3D: for a 2D game, keep a `Navigation.NavMesh` that code makes in a field, and ask it with `ground.find_path(from, to, corners)`." if name.ends_with("2D")
			else "Put a PurrNavigationAgent3D, which has the same members, under this node in its place, and write `PurrNavigationAgent3D` here." if name == "NavigationAgent3D"
			else "The match's agents don't go around obstacles. Bake the NavigationRegion3D around what doesn't move." if name == "NavigationObstacle3D"
			else "Ask the baked regions with `Navigation.find_path(position, goal, corners)`, `Navigation.nearest` or `Navigation.raycast`, or have a PurrNavigationAgent3D tell the way.")


## Whether `e` names one: the class's own field of it or a static function's parameter
static func named(ctx: RefCounted, e: Dictionary) -> bool:
	while e.k == "paren":
		e = e.e
	if e.k == "attr":
		return e.obj.k == "name" and e.obj.id == "self" and of_class(ctx, e.name)
	return e.k == "name" and (ctx.locals[e.id] == TYPE if ctx.locals.has(e.id) else of_class(ctx, e.id))


## Whether a field of the class, or of one it extends, is its node's agent
static func of_class(ctx: RefCounted, field: String) -> bool:
	return not ctx.info.is_empty() and ctx.lower.declaring(ctx.info.get("name", ""), "agents", field) != ""


## The class's own agent, as an expression
static func own(ctx: RefCounted) -> Array:
	return [OWN, TYPE]


# What the code does with one is written in what its function is given: read, or changed
static func _uses(ctx: RefCounted, a: String, changes: bool) -> void:
	ctx.lower.navigation.walks = true
	var how := 2 if changes else 1
	if ctx.sys_params.has(a) and ctx.sys_params[a].kind == "agent":
		ctx.sys_params[a].mode = maxi(ctx.sys_params[a].mode, how)
	else:
		ctx.needs.agent = maxi(ctx.needs.agent, how)


static func _refused(ctx: RefCounted, e: Dictionary, name: String, called: bool) -> Array:
	var bare := name.trim_prefix("set_").trim_prefix("get_")
	var said := "`%s%s` of a PurrNavigationAgent3D" % [name, "()" if called else ""]
	if SIGNALS.has(name):
		ctx.err(e, CODE, "%s is a signal the match sends. Write `#@on(%s.%s)` above the function that hears it." % [said, "agent", name])
	elif name in AVOIDS:
		ctx.err(e, CODE, "%s isn't part of the match, whose agents walk through each other. Move the node by its own velocity, to `get_next_path_position()`." % said)
	elif called and SETTINGS.has(bare):
		ctx.err(e, CODE, "%s isn't part of the match. Write `agent.%s%s`." % [said, bare, " = ..." if name.begins_with("set_") else ""])
	else:
		ctx.err(e, CODE, "%s isn't part of the match. %s" % [said, HAS])
	return ["", ""]


## A member of one read, `a` the agent
static func read(ctx: RefCounted, e: Dictionary, a: String, name: String, target: bool) -> Array:
	if not SETTINGS.has(name):
		return _refused(ctx, e, name, false)
	_uses(ctx, a, target)
	return ["%s.%s" % [a, SETTINGS[name][0]], SETTINGS[name][1]]


## `agent.target_position = goal`, `agent.target_position.y = 0.0`, `agent.navigation_layers |= 4`, which the package has a
## function for: its line goes in `out`. False, with nothing said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var axis := ""
	if t.k == "attr" and t.obj.k == "attr" and t.obj.name == "target_position" and named(ctx, t.obj.obj):
		axis = t.name
		t = t.obj
	if t.k != "attr" or not t.name in ["target_position", "navigation_layers"] or not named(ctx, t.obj):
		return false
	var a: String = ctx.expr(t.obj)[0]
	var v: Array = ctx.expr(s.value)
	if a == "" or v[0] == "":
		return true
	if axis != "" and not axis in ["x", "y", "z"]:
		ctx.err(s.target, CODE, "`target_position` is a Vector3, which has no `%s`." % axis)
		return true
	var type: String = "float" if axis != "" else SETTINGS[t.name][1]
	var takes: Array = {"float": ["int", "float"], "int": ["int"], "Vector3": ["Vector3"]}[type]
	if type == "Vector3" and s.op in ["*=", "/="]:
		takes = ["int", "float", "Vector3"]
	if not v[1] in takes:
		ctx.err(s.value, CODE, "`%s` is %s. This is %s." % [t.name + ("." + axis if axis != "" else ""), PurrLowerLists._a(type), PurrLowerLists._a(v[1])])
		return true
	_uses(ctx, a, true)
	var now: String = "%s.%s" % [a, SETTINGS[t.name][0]]
	var value: String = v[0]
	if s.op != "=":
		value = "%s%s %s (%s)" % [now, "." + axis if axis != "" else "", s.op.trim_suffix("="), v[0]]
	if axis != "":
		value = "float3(%s)" % ", ".join(["x", "y", "z"].map(func(of: String) -> String: return value if of == axis else "%s.%s" % [now, of]))
	out.append({"text": pad + ("Navigation.SetMask(%s.way, %s);" if t.name == "navigation_layers" else "Navigation.SetTarget(%s, %s);") % [a, value], "line": s.line})
	return true


## A method of one called, `a` the agent
static func call_on(ctx: RefCounted, e: Dictionary, a: String, name: String) -> Array:
	var count: int = {"get_navigation_layer_value": 1, "set_navigation_layer_value": 2}.get(name, 0)
	if count == 0 and not ASKS.has(name) and not name in ["is_target_reached", "distance_to_target"]:
		return _refused(ctx, e, name, true)
	if e.args.size() != count:
		ctx.err(e, CODE, "`%s()` of a PurrNavigationAgent3D takes %s." % [name, ["no arguments", "a layer's number, from 1 to 32", "a layer's number, from 1 to 32, and whether it walks there"][count]])
		return ["", ""]
	if count > 0:
		var of: Array = e.args.map(func(arg: Dictionary) -> Array: return ctx.expr(arg))
		if of.any(func(one: Array) -> bool: return one[0] == ""):
			return ["", ""]
		if of[0][1] != "int" or (count == 2 and of[1][1] != "bool"):
			ctx.err(e, CODE, "`%s()` of a PurrNavigationAgent3D takes %s." % [name, "a layer's number, from 1 to 32" + ("" if count == 1 else ", and whether it walks there")])
			return ["", ""]
		_uses(ctx, a, count == 2)
		if count == 1:
			return ["Navigation.Walks(%s.way, %s)" % [a, of[0][0]], "bool"]
		return ["Navigation.SetWalks(%s.way, %s, %s)" % [a, of[0][0], of[1][0]], "void"]
	if name == "is_target_reached":
		_uses(ctx, a, false)
		return [a + ".reached", "bool"]
	if name == "distance_to_target":
		_uses(ctx, a, false)
		return ["Navigation.ToTarget(%s, %s)" % [a, ctx.me()], "float"]
	_uses(ctx, a, true)
	return ["Navigation.%s(%s, %s)" % [ASKS[name][0], a, ctx.me()], ASKS[name][1]]


## The signal of an agent that `#@on(agent.target_reached)` names, as the lowering has a signal's: {} for one of another's.
## A static function names the class: `#@on(PurrNavigationAgent3D.target_reached)`
static func signal_of(lower: RefCounted, info: Dictionary, its: Dictionary) -> Dictionary:
	if its.k != "attr" or its.obj.k != "name":
		return {}
	var whole: bool = its.obj.id == TYPE
	if not whole and (info.is_empty() or lower.declaring(info.name, "agents", its.obj.id) == ""):
		return {}
	if not SIGNALS.has(its.name):
		lower._error(its.line, its.col, CODE, "`%s` is no signal of the match's PurrNavigationAgent3D%s. It has `path_changed`, `waypoint_reached`, `target_reached` and `navigation_finished`." % [
			its.name, ", whose agents walk through each other" if its.name in AVOIDS else ""])
		return {"kind": ""}
	lower.navigation.walks = true
	return {"kind": "agent_event", "purr_event": SIGNALS[its.name][0], "sig_name": (TYPE + "." if info.is_empty() else "") + its.name, "filter_cls": ""}


## What a signal carries, by its name: its fields, by GDScript's types
static func carries(sig_name: String) -> Dictionary:
	return SIGNALS[sig_name.trim_prefix(TYPE + ".")][1]
