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
	"navigation_layers": ["way.mask", "int"], "target_position": ["way.destination", "Vector3"],
	"avoidance_enabled": ["avoids", "bool"], "velocity": ["velocity", "Vector3"], "max_speed": ["maxSpeed", "float"],
	"radius": ["radius", "float"], "height": ["height", "float"], "neighbor_distance": ["sight.range", "float"],
	"max_neighbors": ["sight.most", "int"], "time_horizon_agents": ["sight.horizon", "float"], "time_horizon_obstacles": ["sight.obstacles", "float"],
	"avoidance_layers": ["layers", "int"], "avoidance_mask": ["sight.mask", "int"], "avoidance_priority": ["priority", "float"],
	"use_3d_avoidance": ["volume", "bool"], "keep_y_velocity": ["keepsHeight", "bool"]}

## ...those of them the package has a function for, as more changes than the field: what sets one, of the agent and the value
const SET_BY := {"target_position": "Navigation.SetTarget({a}, {0})", "navigation_layers": "Navigation.SetMask({a}.way, {0})",
	"velocity": "Navigation.SetVelocity({a}, {0})", "avoidance_enabled": "Navigation.SetAvoids({a}, {0})"}

## What it says as it's asked, which looks for the way first: [the package's, its type]
const ASKS := {"get_next_path_position": ["NextPlace", "Vector3"], "is_navigation_finished": ["Finished", "bool"],
	"is_target_reachable": ["Reachable", "bool"], "get_final_position": ["LastPlace", "Vector3"],
	"get_current_navigation_path": ["PathOf", "Array[Vector3]"], "get_current_navigation_path_index": ["CornerOf", "int"]}

## What it's called with: [the line it becomes, what it takes, what that is, what it says]. One that says nothing changes it
const CALLS := {
	"set_target_position": [SET_BY.target_position, ["Vector3"], "where it's to go", "void"],
	"set_velocity": [SET_BY.velocity, ["Vector3"], "the velocity it wants", "void"],
	"set_velocity_forced": ["Navigation.ForceVelocity({a}, {0})", ["Vector3"], "the velocity it has already", "void"],
	"get_navigation_layer_value": ["Navigation.Walks({a}.way, {0})", ["int"], "a layer's number, from 1 to 32", "bool"],
	"set_navigation_layer_value": ["Navigation.SetWalks({a}.way, {0}, {1})", ["int", "bool"], "a layer's number, from 1 to 32, and whether it walks there", "void"],
	"get_avoidance_layer_value": ["Navigation.HasLayer({a}.layers, {0})", ["int"], "a layer's number, from 1 to 32", "bool"],
	"set_avoidance_layer_value": ["{a}.layers = Navigation.WithLayer({a}.layers, {0}, {1})", ["int", "bool"], "a layer's number, from 1 to 32, and whether it's on it", "void"],
	"get_avoidance_mask_value": ["Navigation.HasLayer({a}.sight.mask, {0})", ["int"], "a layer's number, from 1 to 32", "bool"],
	"set_avoidance_mask_value": ["{a}.sight.mask = Navigation.WithLayer({a}.sight.mask, {0}, {1})", ["int", "bool"], "a layer's number, from 1 to 32, and whether it goes around those on it", "void"]}

## The one of its signals no event is sent for: a function that hears it runs as a tick does, once the agents have gone
## around each other (PurrLower._safe)
const SAFE := "velocity_computed"

## Its signals: the match's event that each is, and what that carries, by GDScript's types. A Dictionary is Godot's own, `details`,
## which code reads by its keys (detail)
const SIGNALS := {"path_changed": ["Navigation.PathChanged", {}], "waypoint_reached": ["Navigation.WaypointReached", {"details": DETAILS}],
	"link_reached": ["Navigation.LinkReached", {"details": DETAILS}], "target_reached": ["Navigation.TargetReached", {}], "navigation_finished": ["Navigation.PathFinished", {}],
	SAFE: ["", {"safe_velocity": "Vector3"}]}

const DETAILS := "Dictionary"
## ...and what such a parameter is to the code that has it: a corner's, where a link may begin, or that of a link
const TOLD := {"waypoint_reached": "Waypoint", "link_reached": "Crossing"}
## The keys of both, and those there where a link begins: [the type, what has it]
const KEYS := {"position": "Vector3", "type": "int", "owner": "Entity:NavigationLink3D"}
const ENDS := {"link_entry_position": "entry", "link_exit_position": "exit"}
## What `type` is, by Godot's names
const SEGMENTS := {"PATH_SEGMENT_TYPE_REGION": 0, "PATH_SEGMENT_TYPE_LINK": 1}

const HAS := "Simulated code can set `target_position`, `path_desired_distance`, `target_desired_distance`, `path_max_distance`, " \
	+ "`path_height_offset`, `navigation_layers`, `velocity` and what's under Avoidance in the Inspector, and call `get_next_path_position()`, " \
	+ "`is_navigation_finished()`, `is_target_reached()`, `is_target_reachable()`, `distance_to_target()`, `get_final_position()`, " \
	+ "`get_current_navigation_path()` and `get_current_navigation_path_index()`."

## What code sets of whom an agent goes around, so that its scene doesn't say it (PurrBuildNavigation.avoids_set)
const MINDS: Array[String] = ["avoidance_enabled", "use_3d_avoidance", "avoidance_mask", "set_avoidance_mask_value"]


## What code is told that names one of Godot's own navigation classes, `written`: the match's words for it. "" for any other
static func godots(written: String) -> String:
	var its := RegEx.create_from_string("(?<![.\\w])Navigation(Agent|Server|Region|Obstacle|Link|Path)\\w*").search(written)
	if its == null or its.get_string() in PurrLowerObstacle.TYPES:   # (which the match has)
		return ""
	var name := its.get_string()
	return "Simulated code can't use Godot's own navigation (`%s`), which every machine would work out differently. " % name \
		+ ("The match's is 3D: for a 2D game, keep a `Navigation.NavMesh` that code makes in a field, and ask it with `ground.find_path(from, to, corners)`." if name.ends_with("2D")
			else "Put a PurrNavigationAgent3D, which has the same members, under this node in its place, and write `PurrNavigationAgent3D` here." if name == "NavigationAgent3D"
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


static func _minds(ctx: RefCounted, name: String, sets: bool) -> void:
	if sets and name in MINDS:
		ctx.lower.navigation.avoids_set = true
	if sets and name in ["navigation_layers", "set_navigation_layer_value"]:
		ctx.lower.navigation.layers_set = true


## Whether a name of the code's is `details`
static func tells(ctx: RefCounted, e: Dictionary) -> bool:
	return e.k == "name" and ctx.locals.get(e.id, "") in TOLD.values()


# Which key of `details` an expression reads: `details.position`, `details["position"]` or `details.get("position")`
static func _key(e: Dictionary) -> String:
	if e.k == "attr":
		return e.name
	if e.k == "index":
		return e.index.text if e.index.k == "str" else ""
	return e.args[0].text if e.callee.name in ["get", "has"] and not e.args.is_empty() and e.args[0].k == "str" else ""


## Whether an expression is `details.owner`, the link that begins there
static func is_owner(ctx: RefCounted, e: Dictionary) -> bool:
	var of: Dictionary = e.callee if e.k == "call" else e
	return of.k in ["attr", "index"] and tells(ctx, of.obj) and _key(e) == "owner"


## `details` of `waypoint_reached` and `link_reached` as code has it, by its keys, and `details.has("link_exit_position")`. [] for any
## expression of another
static func detail(ctx: RefCounted, e: Dictionary, target := false) -> Array:
	var of: Dictionary = e.callee if e.k == "call" else e
	if not of.k in ["attr", "index"] or not tells(ctx, of.obj):
		return []
	var key := _key(e)
	var told: String = ctx.renamed.get(of.obj.id, of.obj.id)
	var link: bool = ctx.locals[of.obj.id] == TOLD.link_reached
	if e.k == "call" and of.name == "has" and key != "":
		return has(ctx, of.obj, key)
	if not KEYS.has(key) and not ENDS.has(key):
		ctx.err(e, CODE, "The match has no RIDs. Compare the node: `%s.owner == way`, with `@onready var way: NavigationLink3D = $Way`." % of.obj.id if key == "rid"
			else "%s `%s` has `position`, `type`, `owner`, `link_entry_position` and `link_exit_position`: `%s.position`." % ["There's no `%s`." % key if key != "" else "Read it by one of its names.", of.obj.id, of.obj.id])
		return ["", ""]
	if target:
		var type: String = KEYS.get(key, "Vector3")
		ctx.err(e, CODE, "`%s` says what happened, and can't be changed. Copy it first: `var at: %s = %s.%s`." % [of.obj.id, type.trim_prefix("Entity:"), of.obj.id, key])
		return ["", ""]
	if e.k == "call" and e.args.size() > 1 and not link and ENDS.has(key):   # `details.get("link_exit_position", goal)`
		var other: Array = ctx.expr(e.args[1])
		if other[1] == "Vector3":
			return ["(%s.overLink.any ? %s.overLink.%s : %s)" % [told, told, ENDS[key], other[0]], "Vector3"]
		if other[0] != "":
			ctx.err(e.args[1], CODE, "`%s` is a Vector3. This is %s." % [key, PurrLowerLists._a(other[1])])
		return ["", ""]
	match key:
		"position":
			return [told + ".position", "Vector3"]
		"type":
			return [str(SEGMENTS.PATH_SEGMENT_TYPE_LINK) if link else "(%s.overLink.any ? 1 : 0)" % told, "int"]
		"owner":
			return [told + ".overLink.link", KEYS.owner]
	return [("%s.overLink.%s" if link else "Godot.Begun(%s.overLink).%s") % [told, ENDS[key]], "Vector3"]


## `details.has("link_exit_position")`, `"link_exit_position" in details`
static func has(ctx: RefCounted, details: Dictionary, key: String) -> Array:
	var link: bool = ctx.locals[details.id] == TOLD.link_reached
	return [ctx.renamed.get(details.id, details.id) + ".overLink.any" if ENDS.has(key) and not link else str(KEYS.has(key) or ENDS.has(key)), "bool"]


## What a line of code says of how the agent's node goes, or the function `name` hears, which the build holds the scenes' nodes
## to (PurrBuildNavigation._unheard)
static func says(ctx: RefCounted, does: String, line: int, col: int, name := "") -> void:
	var params: Array = ctx.sys_params.values()
	var one := {"does": does, "file": ctx.lower._file, "line": line, "col": col, "name": name,
		"classes": [ctx.info.name] if not ctx.info.is_empty() else params.filter(func(p: Dictionary) -> bool: return p.kind == "comp").map(func(p: Dictionary) -> String: return p.cls),
		"sure": not ctx.info.is_empty() or ctx.kind == "system" and params.all(func(p: Dictionary) -> bool: return p.kind in ["comp", "agent", "animator"])}
	if not ctx.planning and not ctx.lower.navigation.velocities.has(one):
		ctx.lower.navigation.velocities.append(one)


static func _refused(ctx: RefCounted, e: Dictionary, name: String, called: bool) -> Array:
	var bare := name.trim_prefix("set_").trim_prefix("get_")
	var said := "`%s%s` of a PurrNavigationAgent3D" % [name, "()" if called else ""]
	if SIGNALS.has(name):
		ctx.err(e, CODE, "%s is a signal the match sends. Write `#@on(%s.%s)` above the function that hears it." % [said, "agent", name])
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
	_minds(ctx, name, target)
	return ["%s.%s" % [a, SETTINGS[name][0]], SETTINGS[name][1]]


## `agent.target_position = goal`, `agent.velocity.y = 0.0`, `agent.navigation_layers |= 4`, which the package has a function
## for: its line goes in `out`. False, with nothing said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var axis := ""
	if not detail(ctx, t, true).is_empty():
		return true
	if t.k == "attr" and t.obj.k == "attr" and SET_BY.has(t.obj.name) and SETTINGS[t.obj.name][1] == "Vector3" and named(ctx, t.obj.obj):
		axis = t.name
		t = t.obj
	if t.k != "attr" or not SET_BY.has(t.name) or not named(ctx, t.obj):
		return false
	var a: String = ctx.expr(t.obj)[0]
	var v: Array = ctx.expr(s.value)
	if a == "" or v[0] == "":
		return true
	if axis != "" and not axis in ["x", "y", "z"]:
		ctx.err(s.target, CODE, "`%s` is a Vector3, which has no `%s`." % [t.name, axis])
		return true
	var type: String = "float" if axis != "" else SETTINGS[t.name][1]
	var takes: Array = ["int", "float"] if type == "float" else [type]
	if type == "Vector3" and s.op in ["*=", "/="]:
		takes = ["int", "float", "Vector3"]
	if not v[1] in takes:
		ctx.err(s.value, CODE, "`%s` is %s. This is %s." % [t.name + ("." + axis if axis != "" else ""), PurrLowerLists._a(type), PurrLowerLists._a(v[1])])
		return true
	_uses(ctx, a, true)
	_minds(ctx, t.name, true)
	if t.name == "velocity":
		says(ctx, PurrBuildNavigation.WANTS, s.line, t.col)
	var now: String = "%s.%s" % [a, SETTINGS[t.name][0]]
	var value: String = v[0]
	if s.op != "=":
		value = "%s%s %s (%s)" % [now, "." + axis if axis != "" else "", s.op.trim_suffix("="), v[0]]
	if axis != "":
		value = "float3(%s)" % ", ".join(["x", "y", "z"].map(func(of: String) -> String: return value if of == axis else "%s.%s" % [now, of]))
	out.append({"text": pad + SET_BY[t.name].format({"a": a, "0": value}) + ";", "line": s.line})
	return true


## A method of one called, `a` the agent
static func call_on(ctx: RefCounted, e: Dictionary, a: String, name: String) -> Array:
	if CALLS.has(name):
		var takes: Array = CALLS[name][1]
		var of: Array = e.args.map(func(arg: Dictionary) -> Array: return ctx.expr(arg))
		if of.any(func(one: Array) -> bool: return one[0] == ""):
			return ["", ""]
		if of.map(func(one: Array) -> String: return one[1]) != takes:
			ctx.err(e, CODE, "`%s()` of a PurrNavigationAgent3D takes %s." % [name, ("a Vector3, " if takes[0] == "Vector3" else "") + CALLS[name][2]])
			return ["", ""]
		_uses(ctx, a, CALLS[name][3] == "void")
		_minds(ctx, name, true)
		if name in ["set_velocity", "set_velocity_forced"]:
			says(ctx, PurrBuildNavigation.WANTS if name == "set_velocity" else PurrBuildNavigation.GOES, e.line, e.col)
		return [CALLS[name][0].format({"a": a, "0": of[0][0], "1": of.back()[0]}), CALLS[name][3]]
	if not ASKS.has(name) and not name in ["is_target_reached", "distance_to_target"]:
		return _refused(ctx, e, name, true)
	if not e.args.is_empty():
		ctx.err(e, CODE, "`%s()` of a PurrNavigationAgent3D takes no arguments." % name)
		return ["", ""]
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
static func signal_of(lower: RefCounted, info: Dictionary, its: Dictionary, bkind: String) -> Dictionary:
	if its.k != "attr" or its.obj.k != "name":
		return {}
	var whole: bool = its.obj.id == TYPE
	if not whole and (info.is_empty() or lower.declaring(info.name, "agents", its.obj.id) == ""):
		return _of_godots(lower, info, its)
	if not SIGNALS.has(its.name):
		lower._error(its.line, its.col, CODE, "`%s` is no signal of the match's PurrNavigationAgent3D. It has `velocity_computed`, `path_changed`, `waypoint_reached`, `link_reached`, `target_reached` and `navigation_finished`." % its.name)
		return {"kind": ""}
	if its.name == SAFE and bkind == "verified":
		lower._error(its.line, its.col, CODE, "`velocity_computed` comes with every frame here, as this machine shows the match, so there is none to wait for. Remove `@verified`.")
		return {"kind": ""}
	lower.navigation.walks = true
	return {"kind": "agent_safe" if its.name == SAFE else "agent_event", "purr_event": SIGNALS[its.name][0], "sig_name": (TYPE + "." if info.is_empty() else "") + its.name, "filter_cls": ""}


# ...and of Godot's own agent, which is said to be the match's to be
static func _of_godots(lower: RefCounted, info: Dictionary, its: Dictionary) -> Dictionary:
	if not SIGNALS.has(its.name):
		return {}
	var type: String = its.obj.id
	for fields in ["fields", "local_fields"]:
		var of: String = "" if info.is_empty() else lower.declaring(info.name, fields, its.obj.id)
		if of != "":
			type = lower._classes[of][fields][its.obj.id].type
	if godots(type) == "":
		return {}
	lower._error(its.line, its.col, CODE, godots(type))
	return {"kind": ""}


## What a signal carries, by its name: its fields, by GDScript's types
static func carries(sig_name: String) -> Dictionary:
	return SIGNALS[sig_name.trim_prefix(TYPE + ".")][1]


## ...and what a Dictionary of its is to the code that has it, one of TOLD
static func told_as(sig_name: String) -> String:
	return TOLD[sig_name.trim_prefix(TYPE + ".")]
