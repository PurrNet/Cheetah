## A NavigationObstacle3D, a NavigationRegion3D and a NavigationLink3D that simulated code reads and sets: `@onready var door:
## NavigationObstacle3D = $Door`, an exported field, a list of them, or `$NavigationObstacle3D.radius` where it's used; and what
## code gives a node, a `Navigation.Obstacle` (`Navigation.set_obstacle`) or a list of `Navigation.Link` (`Navigation.set_links`).
## Each node is an entity of the match, under what its node is under, with a Godot.NavigationObstacle, a Godot.NavigationRegion
## (packages/godot/obstacles.purr) or the package's own Navigation.Link (packages/godot/links.purr). PurrLowerCtx asks here
## of what a line reads, sets or calls of one; `ctx` is one and `lower` its PurrLower, neither named, as a cycle of names
## leaks the scripts at exit
@tool
class_name PurrLowerObstacle
extends RefCounted

const OBSTACLE := "NavigationObstacle3D"
const REGION := "NavigationRegion3D"
const LINK := "NavigationLink3D"
const TYPES: Array[String] = [OBSTACLE, REGION, LINK]

## What `NavigationObstacle3D.new()` and the like is told, which makes a node of this machine's alone
const MAKES := {OBSTACLE: "For an obstacle that code makes, write `Navigation.set_obstacle(self, shape)`, with `var shape := Navigation.Obstacle.new()` and its `radius` or `vertices`.",
	REGION: "For ground that code makes, write `Navigation.set_ground(self, Navigation.NavMesh.from_mesh(floor))`.",
	LINK: "For a link that code makes, write `Navigation.set_links(self, [way])`, with `var way := Navigation.Link.new()` and its `start_position` and `end_position`."}

## The types of the values that `Navigation.set_obstacle` and `Navigation.set_links` take: [what each is in the match, the node it's as]
const VALUES := {"Navigation.Obstacle": ["Godot.Obstacle", OBSTACLE], "Navigation.Link": ["Navigation.LinkInfo", LINK]}

## An obstacle's members, by Godot's names, which are the package's too
const SETTINGS := {"radius": "float", "height": "float", "vertices": "Array[Vector3]", "velocity": "Vector3", "avoidance_enabled": "bool",
	"avoidance_layers": "int", "use_3d_avoidance": "bool", "affect_navigation_mesh": "bool", "carve_navigation_mesh": "bool"}
## ...and a region's
const SWITCHES := {"enabled": "bool", "navigation_layers": "int"}
## ...and a link's, which the package has by names of its own
const WAYS := {"enabled": "bool", "bidirectional": "bool", "navigation_layers": "int", "start_position": "Vector3", "end_position": "Vector3",
	"enter_cost": "float", "travel_cost": "float"}
const FIELDS := {"bidirectional": "bothWays", "navigation_layers": "mask", "start_position": "start", "end_position": "end", "enter_cost": "entering", "travel_cost": "cost"}

## How far from its ends a link joins ground, a ball: the project's setting, and what it is where nothing is set, which is the package's too
const REACH := "navigation/3d/default_link_connection_radius"

## The functions of the package that a layer's number is asked and set by, and where a link's ends are in the world, of each class
const LAYERS := {"get_avoidance_layer_value": "OnAvoidanceLayer", "set_avoidance_layer_value": "SetAvoidanceLayer",
	"get_navigation_layer_value": "OnNavigationLayer", "set_navigation_layer_value": "SetNavigationLayer"}
const LINK_LAYERS := {"get_navigation_layer_value": "OnLinkLayer", "set_navigation_layer_value": "SetLinkLayer"}
const GLOBAL := {"get_global_start_position": "LinkStart", "set_global_start_position": "SetLinkStart",
	"get_global_end_position": "LinkEnd", "set_global_end_position": "SetLinkEnd"}

## What's changed of an obstacle that leaves the ground it was baked into as it was, or of a link that is then somewhere else
const LEAVES: Array[String] = ["affect_navigation_mesh", "radius", "height", "vertices", "start_position", "end_position", "position", "global_position", "rotation", "global_rotation",
	"rotation_degrees", "global_rotation_degrees", "quaternion", "basis", "global_basis", "transform", "global_transform", "scale"]


static func is_one(type: String) -> bool:
	return type.trim_prefix("Entity:") in TYPES and type.begins_with("Entity:")


## Whether a field's type holds one, or several
static func holds(type: String) -> bool:
	return type.trim_prefix("Array[").trim_suffix("]") in TYPES


static func _of(type: String) -> Dictionary:
	return SETTINGS if type.ends_with(OBSTACLE) else WAYS if type.ends_with(LINK) else SWITCHES


# A member as the package has it
static func _field(type: String, name: String) -> String:
	return FIELDS.get(name, name) if type == LINK else name


## A member of one of VALUES read or set, `o` it as [text, type]: [] for none
static func of_value(o: Array, name: String) -> Array:
	var type: String = VALUES[o[1]][1]
	return ["%s.%s" % [o[0], _field(type, name)], _of(type)[name]] if _of(type).has(name) else []


## ...and a new one, by its type
static func made(lower: RefCounted, value: String) -> String:
	lower.navigation.named[VALUES[value][1]] = true
	return VALUES[value][0] + (" { %s }" % ", ".join(["mask = 1"] + reach()) if value == "Navigation.Link" else " { }")


## How far a link of this project reaches, where that isn't the package's own
static func reach() -> Array:
	var far: float = ProjectSettings.get_setting(REACH, 1.0)
	return [] if far == 1.0 else ["reach = " + PurrLower._float(far)]


# Code has the match's own of these, whatever its scenes have
static func _uses(ctx: RefCounted, type: String, how := 1) -> void:
	ctx.needs.world = maxi(ctx.needs.world, how)
	ctx.lower.navigation.named[type.trim_prefix("Entity:")] = true


## A member of one read, `o` it as [text, type]: [] for another node's, and for its place, which any node has
static func read(ctx: RefCounted, e: Dictionary, o: Array, name: String) -> Array:
	if not is_one(o[1]):
		return []
	var type: String = o[1].trim_prefix("Entity:")
	if _of(type).has(name):
		_uses(ctx, type)
		return ["Godot.%s(world, %s).%s" % ["ObstacleOf" if type == OBSTACLE else "LinkOf" if type == LINK else "RegionOf", o[0], _field(type, name)], _of(type)[name]]
	return _refused(ctx, e, type, name, false) if _has(type, name) else []


# Whether Godot's class has a member of its own by a name, a property or a method
static func _has(type: String, name: String) -> bool:
	return ClassDB.class_has_method(type, name, true) or ClassDB.class_get_property_list(type, true).any(func(p: Dictionary) -> bool: return p.name == name)


static func _refused(ctx: RefCounted, e: Dictionary, type: String, name: String, called: bool) -> Array:
	var bare := name.trim_prefix("set_").trim_prefix("get_")
	var said := "`%s%s` of a %s isn't part of the match." % [name, "()" if called else "", type]
	if called and _of(type).has(bare):
		said = "`%s()` of a %s takes %s. Write `%s.%s%s`." % [name, type, "one value" if name.begins_with("set_") else "no arguments", ctx._gd_src(e.callee.obj), bare, " = ..." if name.begins_with("set_") else ""]
	elif bare in ["navigation_map", "rid", "region_rid"]:
		said += " The match has no maps and no RIDs: each obstacle is in the way on every ground it stands on." if type == OBSTACLE \
			else " The match has no maps and no RIDs: a link joins whatever ground is at its ends, for the agents that have one of its `navigation_layers`." if type == LINK \
			else " The match has no maps and no RIDs: agents walk every region whose `navigation_layers` they have."
	elif type == REGION and name in ["navigation_mesh", "bake_navigation_mesh", "travel_cost", "enter_cost", "use_edge_connections"]:
		said += " The match has the region as it was baked in the editor, and code can set its `enabled` and `navigation_layers`." \
			+ (" For ground that code makes, write `Navigation.set_ground(self, Navigation.NavMesh.from_mesh(floor))`." if "mesh" in name else "")
	elif type == LINK and called:
		said = "`%s()` of a %s takes %s." % [name, type, "a place in the world, a Vector3" if name.begins_with("set_") else "no arguments"]
	else:
		said += " Simulated code can read and set its `%s`." % "`, `".join(PackedStringArray(_of(type).keys()))
	ctx.err(e, PurrLowerAgent.CODE, said)
	return ["", ""]


## What a method of one is refused as, before what it's given is looked at: [] for one that the match has
static func lacks(ctx: RefCounted, e: Dictionary) -> Array:
	if e.callee.k != "attr":
		return []
	var on: Dictionary = e.callee.obj
	if on.k == "attr" and on.name == "vertices" and e.callee.name in PurrLower.MUTATING_METHODS and _named(ctx, on.obj):
		ctx.err(e, PurrLowerAgent.CODE, "`%s` hands out a copy, so this changes nothing of the obstacle. Change an array of your own and set that: `%s = corners`." % [ctx._gd_src(on), ctx._gd_src(on)])
		return ["", ""]
	var type := _type(ctx, on)
	if type == "" or LAYERS.has(e.callee.name) or GLOBAL.has(e.callee.name) or not _has(type, e.callee.name):
		return []
	var asked := _member(type, e.callee.name, "is_" if e.callee.name.begins_with("is_") else "get_")
	return ctx.expr(e.callee.merged({"name": asked}, true)) if asked != "" and e.args.is_empty() else _refused(ctx, e, type, e.callee.name, true)


# The member that a method of Godot's gets or sets: `set_radius()` is `radius`. "" for any other method
static func _member(type: String, method: String, does: String) -> String:
	return method.trim_prefix(does) if method.begins_with(does) and _of(type).has(method.trim_prefix(does)) else ""


## `door.set_radius(2.0)` on a line of its own, which sets it as `door.radius = 2.0` does
static func stated(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	if s.e.k != "call" or s.e.callee.k != "attr" or s.e.args.size() != 1:
		return false
	var type := _type(ctx, s.e.callee.obj)
	var name := _member(type, s.e.callee.name, "set_") if type != "" else ""
	return name != "" and assign(ctx, s.merged({"k": "assign", "op": "=", "target": s.e.callee.merged({"name": name}, true), "value": s.e.args[0]}), pad, out)


## A method of one called on it, `of` what it's given: [] for another node's, and for one any node has
static func call_on(ctx: RefCounted, e: Dictionary, o: Array, name: String, of: Array) -> Array:
	if not is_one(o[1]):
		return []
	var type: String = o[1].trim_prefix("Entity:")
	if name in ["queue_free", "translate", "rotate_y", "rotate", "look_at", "reparent", "global_translate", "translate_object_local"]:
		_changed(ctx, e.callee.obj, "global_position")
		return []
	if not _has(type, name):
		return []
	var sets := name.begins_with("set_")
	if GLOBAL.has(name):
		if of.map(func(one: Array) -> String: return one[1]) != (["Vector3"] if sets else []):
			return _refused(ctx, e, type, name, true)
		if sets:
			_changed(ctx, e.callee.obj, "global_position")
		_uses(ctx, type, 2 if sets else 1)
		return ["Godot.%s(world, %s)" % [GLOBAL[name], ", ".join([o[0]] + of.map(func(one: Array) -> String: return one[0]))], "void" if sets else "Vector3"]
	if of.map(func(one: Array) -> String: return one[1]) != (["int", "bool"] if sets else ["int"]):
		ctx.err(e, PurrLowerAgent.CODE, "`%s()` of a %s takes a layer's number, from 1 to 32%s." % [name, type, ", and whether it's on it" if sets else ""])
		return ["", ""]
	_uses(ctx, type, 2 if sets else 1)
	return ["Godot.%s(world, %s, %s)" % [(LINK_LAYERS if type == LINK else LAYERS)[name], o[0], ", ".join(of.map(func(one: Array) -> String: return one[0]))], "void" if sets else "bool"]


## `door.affect_navigation_mesh = not open`, `door.velocity.x = 2.0`, `door.vertices[0] = corner`, `region.enabled = false`: its
## line goes in `out`. False, with nothing said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var axis := ""
	var at := []   # Which of its vertices
	if t.k == "attr" and t.obj.k in ["attr", "index"] and not _named(ctx, t.obj):
		axis = t.name
		t = t.obj
	if t.k == "index" and t.obj.k == "attr" and t.obj.name == "vertices":
		at = [t.index]
		t = t.obj
	if t.k != "attr" or not _named(ctx, t.obj):
		return false
	var type := _type(ctx, t.obj)
	if type != REGION and t.name in LEAVES:
		_changed(ctx, t.obj, t.name)
	if not _of(type).has(t.name):
		if _has(type, t.name):
			_refused(ctx, t, type, t.name, false)
			return true
		return false
	var its: String = _of(type)[t.name]
	if axis != "" and (not axis in ["x", "y", "z"] or its != "Vector3" and at.is_empty()):
		ctx.err(s.target, PurrLowerAgent.CODE, "`%s` is %s, which has no `%s`." % [t.name, PurrLowerLists._a(its if at.is_empty() else "Vector3"), axis])
		return true
	if s.op != "=" and at.is_empty() and (its == "bool" or its.begins_with("Array")):
		ctx.err(s.target, PurrLowerAgent.CODE, "Set all of `%s` at once: `%s = ...`." % [t.name, ctx._gd_src(t)])
		return true
	var o: Array = ctx.expr(t.obj)
	var i: Array = ctx.expr(at[0]) if not at.is_empty() else ["0", "int"]
	var v: Array = ctx.expr(s.value)
	if o[0] == "" or v[0] == "" or i[0] == "":
		return true
	if not at.is_empty():
		its = "Vector3"
	var part := "" if at.is_empty() else "[%s]" % i[0]
	if axis != "":
		its = "float"
		part += "." + axis
	var takes: Array = ["int", "float"] if its == "float" else [its]
	if its == "Vector3" and s.op in ["*=", "/="]:
		takes = ["int", "float", "Vector3"]
	if not v[1] in takes:
		ctx.err(s.value, PurrLowerAgent.CODE, "`%s%s` is %s. This is %s." % [t.name, "" if part == "" else "[...]" + part.get_slice("]", 1) if not at.is_empty() else part,
			PurrLowerLists._a(its), PurrLowerLists._a(v[1])])
		return true
	_uses(ctx, type, 2)
	out.append({"text": pad + ctx._edited(component_of(type), o[0], "edited.%s%s%s %s %%s;" % [{OBSTACLE: "shape.", LINK: "info."}.get(type, ""), _field(type, t.name), part, s.op], [v[0]]), "line": s.line})
	return true


# Whether an expression is one, asked before anything is written of it
static func _named(ctx: RefCounted, e: Dictionary) -> bool:
	return _type(ctx, e) != ""


static func _type(ctx: RefCounted, e: Dictionary) -> String:
	while e.k == "paren":
		e = e.e
	if e.k == "binary" and e.op == "as":
		return e.r.id if e.r.k == "name" and e.r.id in TYPES else ""
	if PurrLowerAgent.is_owner(ctx, e):
		return LINK
	var type := ""
	if e.k == "index":
		type = PurrLowerVehicle._type_of(ctx, e.obj)
		type = "" if not type.begins_with("Array[") else type.trim_prefix("Array[").trim_suffix("]")
	else:
		type = PurrLowerVehicle._type_of(ctx, e)
	return type.trim_prefix("Entity:") if is_one(type) else ""


## `details.owner == $Nobody`: says so of a link compared with a node that is never one, or `in` a list of such. false for any
## other comparison
static func never_same(ctx: RefCounted, e: Dictionary) -> bool:
	for sides: Array in [[e.l, e.r], [e.r, e.l]]:
		if _type(ctx, sides[0]) != LINK:
			continue
		var with := PurrLowerLists.written(sides[1])
		for one: Dictionary in with.items if with.k == "array" else [with]:
			one = PurrLowerLists.written(one)
			var type := PurrLowerVehicle._type_of(ctx, one).trim_prefix("Entity:")
			if not _path(one).is_empty():
				var none := no_node(ctx, one)
				ctx.err(one, PurrLowerAgent.CODE, none + "Name a NavigationLink3D by its path from this node." if none != "" else
					"`%s` is no NavigationLink3D, and `%s` is one. Name the link by its path from this node. For a node that code gave its links, compare an `@export` field that holds it." % [_path(one)[0], ctx._gd_src(sides[0])])
				return true
			if type == "RayCast" or type in TYPES and type != LINK:
				ctx.err(one, PurrLowerAgent.CODE, "`%s` is a %s, and `%s` is a NavigationLink3D, so they are never the same node. Name the link by its path from this node." % [ctx._gd_src(one), type, ctx._gd_src(sides[0])])
				return true
	return false


# `$Nobody` or `get_node("Nobody")`: [as it's written, its path]. [] for anything else
static func _path(e: Dictionary) -> Array:
	if e.k == "scene_node":
		return [e.text, e.text.trim_prefix("$")]
	if e.k == "call" and e.callee.k == "name" and e.callee.id in ["get_node", "get_node_or_null"] and e.args.size() == 1 and e.args[0].k == "str":
		return ["%s(\"%s\")" % [e.callee.id, e.args[0].text], e.args[0].text]
	return []


## What's said first of such a path that no scene of the project has a node at. "" where one has, or where that isn't known
static func no_node(ctx: RefCounted, e: Dictionary) -> String:
	var path := _path(e)
	return "" if path.is_empty() or not ctx.lower.kind_finder.is_valid() or path[1].get_file() in ["", "..", "."] or ctx.lower.kind_finder.call(ctx.lower._file, path[1]) != "" \
		else "No .tscn of the project has a node at `%s`. " % path[0]


# Code that changes an obstacle a field holds, so that the ground it was baked into isn't right any more: the build looks at
# what the scenes set that field to (PurrBuildNavigation._baked_in)
static func _changed(ctx: RefCounted, e: Dictionary, _name: String) -> void:
	if e.k == "data_raw":   # (in a local ahead of the line)
		e = ctx._kept.get(e.text, e)
	while e.k == "paren" or e.k == "binary" and e.op == "as":
		e = e.e if e.k == "paren" else e.l
	if e.k == "index":
		e = e.obj
	var cls: String = ctx.info.get("name", "")
	if e.k == "name" and ctx.locals.has(e.id):
		return
	if e.k == "attr" and (e.obj.k != "name" or e.obj.id != "self"):
		cls = PurrLowerVehicle._type_of(ctx, e.obj).trim_prefix("Entity:")
	var name: String = e.get("name", "") if e.k == "attr" else e.get("id", "")
	var owner: String = ctx.lower.declaring(cls, "fields", name)
	if owner != "":
		ctx.lower.navigation.changes["%s.%s" % [owner, name]] = true


## The component that a node of one of TYPES has
static func component_of(type: String) -> String:
	return "Navigation.Link" if type == LINK else "Godot." + type.trim_suffix("3D")


## What `Navigation` is asked that changes what's in the way, or the ways there are: [] for any other call. `args`: the call's, each [text, type]
static func gives(ctx: RefCounted, e: Dictionary, name: String, args: Array) -> Array:
	if name == "set_links":
		return _links(ctx, e, args)
	if not name in ["set_obstacle", "remove_obstacle"]:
		return []
	var sets := name == "set_obstacle"
	var on: bool = not args.is_empty() and (args[0][1] == "Entity" or args[0][1].begins_with("Entity:"))
	if args.size() != (2 if sets else 1) or not on or sets and args[1][1] != "Navigation.Obstacle":
		ctx.err(e, "PGD0022", "`Navigation.set_obstacle(node, shape)` takes a simulated node and a `Navigation.Obstacle`: `var shape := Navigation.Obstacle.new()`, `shape.radius = 1.0`, `Navigation.set_obstacle(self, shape)`." if sets
			else "`Navigation.remove_obstacle(node)` takes the node that `Navigation.set_obstacle` gave one: `Navigation.remove_obstacle(self)`.")
		return ["", ""]
	if ctx._flat_node(args[0][1]):
		ctx.err(e, "PGD0022", "`Navigation.%s` is for a 3D node: the ground lies across x and z with y up." % name)
		return ["", ""]
	_uses(ctx, OBSTACLE, 2)
	return ["Godot.%s(%s)" % ["SetObstacle" if sets else "RemoveObstacle", ", ".join(args.map(func(one: Array) -> String: return one[0]))], "void"]


# `Navigation.set_links(self, [way])`
static func _links(ctx: RefCounted, e: Dictionary, args: Array) -> Array:
	var on: bool = not args.is_empty() and (args[0][1] == "Entity" or args[0][1].begins_with("Entity:"))
	if args.size() != 2 or not on or not args[1][1] in ["Array[Navigation.Link]", "EmptyArray"]:
		ctx.err(e, "PGD0022", "`Navigation.set_links(node, links)` takes a simulated node and an `Array[Navigation.Link]`: `var way := Navigation.Link.new()`, `way.end_position = Vector3(0, 0, -4)`, `Navigation.set_links(self, [way])`. An empty list takes them away.")
		return ["", ""]
	if ctx._flat_node(args[0][1]):
		ctx.err(e, "PGD0022", "`Navigation.set_links` is for a 3D node: the ground lies across x and z with y up.")
		return ["", ""]
	_uses(ctx, LINK, 2)
	return ["Navigation.SetLinks(%s, %s)" % [args[0][0], args[1][0]], "void"]


## What a scene's obstacle, region or link is set to, for the build (PurrBuild.describe): its kind and that, [] for any other node
static func describe(node: Node) -> Array:
	var obstacle := node as NavigationObstacle3D
	if obstacle != null:
		var its := {"unique": node.unique_name_in_owner}
		for name: String in SETTINGS:
			its[name] = obstacle.get(name)
		return ["obstacle", its]
	var region := node as NavigationRegion3D
	if region != null:
		return ["region", {"enabled": region.enabled, "navigation_layers": region.navigation_layers, "unique": node.unique_name_in_owner}]
	if node is NavigationLink3D:
		var its := {"unique": node.unique_name_in_owner}
		for name: String in WAYS:
			its[name] = node.get(name)
		return ["link", its]
	return []


## The class the runner has a scene's node by: its own, and for one of these that code may change the component whose fields it
## shows on the node (PurrRunner._show_ground), as it does a TileMapLayer's tiles
static func shown_as(navigation: RefCounted, n: Dictionary) -> String:
	if PurrBuildTiles.has(n):
		return "Godot.TileMapLayer"
	for type: String in TYPES:
		if navigation.named.has(type) and n.has({OBSTACLE: "obstacle", REGION: "region", LINK: "link"}[type]):
			return component_of(type)
	return n.get("class", "")


## Whether an obstacle, as described, has an outline at all
static func sized(its: Dictionary) -> bool:
	return its.radius > 0.0 or its.vertices.size() > 2


## Whether somebody may go over a link as the scene has it
static func leads(its: Dictionary) -> bool:
	return its.enabled and its.navigation_layers != 0 and its.start_position != its.end_position


## The component of an obstacle's entity: what it has otherwise than a new one
static func component(lower: RefCounted, its: Dictionary) -> String:
	var set_to := PackedStringArray()
	for name: String in SETTINGS:
		var value: Variant = its[name]
		if value == ClassDB.class_get_property_default_value(OBSTACLE, name):
			continue
		set_to.append("%s = %s" % [name, "[%s]" % ", ".join(Array(value).map(func(p: Vector3) -> String: return lower._float3(p))) if name == "vertices"
			else lower._float3(value) if value is Vector3 else lower._float(value) if value is float else _bits(value) if value is int else str(value)])
	return "Godot.NavigationObstacle { shape = Godot.Obstacle { %s } }" % ", ".join(set_to)


## ...and of a link's. Its layers are always written: the package's own are all of them
static func link(lower: RefCounted, its: Dictionary) -> String:
	var set_to := PackedStringArray()
	for name: String in WAYS:
		var value: Variant = its[name]
		if name == "navigation_layers" or value != ClassDB.class_get_property_default_value(LINK, name):
			set_to.append("%s = %s" % [_field(LINK, name), lower._float3(value) if value is Vector3 else lower._float(value) if value is float else _bits(value) if value is int else str(value)])
	return "Navigation.Link { info = Navigation.LinkInfo { %s } }" % ", ".join(Array(set_to) + reach())


## ...and of a region's, whose ground is area `area` of surface `index` of what the variable `on` is, "" for its own node; none
## where nobody walks it in this match
static func region(its: Dictionary, on := "") -> String:
	return "Godot.NavigationRegion { %snavigation_layers = %s%s }" % ["" if its.enabled else "enabled = false, ", _bits(its.navigation_layers),
		"" if not its.has("area") else "%s, index = %d, area = %d" % ["" if on == "" else ", on = " + on, its.index, its.area]]


# A layer mask as an int has the bits
static func _bits(mask: int) -> String:
	return str(mask if mask < 0x80000000 else mask - 0x100000000)


## What a game whose code has these (`named`, by their types) says once so that the packages have what they're made of: a
## package leaves out what no game's own Purr names, a comment too
static func said(named: Dictionary) -> String:
	return "\n// (The packages have %s where a game's own Purr says so)\nconst int GodotWalks = int(Navigation.PathStatus.Complete);" % (
		" and ".join(PackedStringArray((["Obstacle"] if named.has(OBSTACLE) else []) + (["NavigationRegion", "SetLayers"] if named.has(REGION) else []) + (["Link"] if named.has(LINK) else []))))
