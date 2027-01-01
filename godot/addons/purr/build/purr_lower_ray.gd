## A RayCast3D or a RayCast2D that simulated code asks: `@onready var ground: RayCast3D = $Ground`, an exported field,
## a list of them, or `$Ground.is_colliding()` where it's used.
## One that code names is an entity of the match, under what its node is under, with a Godot.RayCast
## (packages/godot/rays.purr); any other stays this machine's. PurrLowerCtx asks here of what a line reads, sets or calls
## of one; `ctx` is one and `lower` its PurrLower, neither named, as a cycle of names leaks the scripts at exit
@tool
class_name PurrLowerRay
extends RefCounted

## `RayCast` is the type of a field the parser makes for a node written where it's used (PurrGDParser.RAY_FIELD)
const TYPES := ["RayCast3D", "RayCast2D", "RayCast"]

## What code reads and sets of one: [the component's field, its type; "" for the game's vector]
const SETTINGS := {"enabled": ["enabled", "bool"], "target_position": ["target", ""], "collision_mask": ["mask", "int"],
	"exclude_parent": ["excludeParent", "bool"], "collide_with_areas": ["areas", "bool"], "collide_with_bodies": ["bodies", "bool"],
	"hit_from_inside": ["inside", "bool"]}

## What it met: [what reads it, its type; "" for the game's vector]
const MET := {"is_colliding": ["Godot.RayOf(world, %s).met", "bool"], "get_collision_point": ["Godot.RayOf(world, %s).point", ""],
	"get_collision_normal": ["Godot.RayOf(world, %s).normal", ""], "get_collider": ["Godot.ColliderOf(world, %s)", "Entity"]}

const HAS := "Simulated code can call `force_raycast_update()`, `is_colliding()`, `get_collision_point()`, `get_collision_normal()` and `get_collider()`, and set `enabled`, `target_position`, `collision_mask`, `exclude_parent`, `collide_with_areas`, `collide_with_bodies` and `hit_from_inside`."


static func is_ray(type: String) -> bool:
	return type.begins_with("Entity:") and type.substr(7) in TYPES


## Whether a field's type holds a ray, or several
static func holds(type: String) -> bool:
	return type.trim_prefix("Array[").trim_suffix("]") in TYPES


static func _vector(ctx: RefCounted, type: String) -> String:
	return type if type != "" else "Vector2" if ctx.lower.flat else "Vector3"


static func _uses(ctx: RefCounted, how := 1) -> void:
	ctx.needs.world = maxi(ctx.needs.world, how)
	ctx.lower.physics = true
	ctx.lower.rays_asked = true


static func _unknown(ctx: RefCounted, e: Dictionary, name: String) -> Array:
	var how := ""
	if name.trim_suffix("()") in ["add_exception", "add_exception_rid", "remove_exception", "remove_exception_rid", "clear_exceptions"]:
		how = " To pass a body by, give it a collision layer that the ray's `collision_mask` leaves out."
	ctx.err(e, "PGD0130", "`%s` of a RayCast isn't part of the match. %s%s" % [name, HAS, how])
	return ["", ""]


## A ray's member read, `o` the ray as [text, type]: [] for another node's, and for its place, which any node has
static func read(ctx: RefCounted, e: Dictionary, o: Array, name: String) -> Array:
	if not is_ray(o[1]):
		return []
	if SETTINGS.has(name):
		_uses(ctx)
		var its: String = "Godot.RayOf(world, %s).%s" % [o[0], SETTINGS[name][0]]
		return ["int(%s)" % its if name == "collision_mask" else its, _vector(ctx, SETTINGS[name][1])]
	if name in ["hit_back_faces", "debug_shape_custom_color", "debug_shape_thickness", "collision_layer"]:
		return _unknown(ctx, e, name)
	return []


## A ray's method called on it: [] for another node's, and for one any node has
static func call_on(ctx: RefCounted, e: Dictionary, o: Array, name: String) -> Array:
	if not is_ray(o[1]):
		return []
	if MET.has(name) or name == "force_raycast_update":
		if not e.args.is_empty():
			ctx.err(e, "PGD0130", "`%s()` takes no arguments." % name)
			return ["", ""]
		if MET.has(name):
			_uses(ctx)
			return [MET[name][0] % o[0], _vector(ctx, MET[name][1])]
		_uses(ctx, 2)
		ctx.needs.physics = true
		return ["Godot.UpdateRay(world, physics, %s%s)" % [o[0], _own_place(ctx)], "void"]
	if ClassDB.class_has_method("RayCast2D" if ctx.lower.flat else "RayCast3D", name, true):
		return _unknown(ctx, e, name + "()")
	return []


# The node the code runs for and its place as the code has it, for a ray under it to look from where the code put it
static func _own_place(ctx: RefCounted) -> String:
	if ctx.info.is_empty():
		if ctx.sys_body_base == "":   # A system that hasn't moved its body
			return ""
		var its: String = ctx.sys_body_param if ctx.sys_body_param != "" else "body"
		ctx._mark_sys_body(its, ctx.sys_body_base, false)
		return ", %s, %s" % [ctx.me(), its]
	if ctx.info.get("base", "") in ["", "SimulatedComponent"]:
		return ""
	ctx.needs.xf = maxi(ctx.needs.xf, 1)
	return ", %s, %s" % [ctx.me(), "body" if ctx.body_class else "transform"]


## `ray.enabled = false`, `ray.target_position.y = -2.0`, `ray.collision_mask |= 4`: its line goes in `out`. False, with
## nothing said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var part := ""   # One axis of it
	if t.k == "attr" and t.obj.k == "attr" and t.obj.name == "target_position" and _named(ctx, t.obj.obj):
		part = t.name
		t = t.obj
	if t.k != "attr" or not _named(ctx, t.obj):
		return false
	if not SETTINGS.has(t.name):
		if ClassDB.class_get_property_list("RayCast2D" if ctx.lower.flat else "RayCast3D", true).any(func(p: Dictionary) -> bool: return p.name == t.name):
			_unknown(ctx, t, t.name)
			return true
		return false
	var o: Array = ctx.expr(t.obj)
	var v: Array = ctx.expr(s.value)
	if o[0] == "" or v[0] == "":
		return true
	var type := _vector(ctx, SETTINGS[t.name][1])
	if part != "" and not part in (["x", "y"] if type == "Vector2" else ["x", "y", "z"]):
		ctx.err(t, "PGD0130", "`target_position` is a %s, which has no `%s`." % [type, part])
		return true
	var takes := ["int", "float"] if part != "" else [type]
	if type.begins_with("Vector") and part == "" and s.op in ["*=", "/="]:
		takes = ["int", "float", type]
	if not v[1] in takes or type == "bool" and s.op != "=":
		ctx.err(s.value, "PGD0130", "`%s` is a %s. This is %s %s." % [t.name + ("." + part if part != "" else ""), "float" if part != "" else type,
			"an" if v[1].left(1) in "aeiouAEIOU" else "a", v[1]])
		return true
	_uses(ctx, 2)
	if t.name == "enabled":
		out.append({"text": "%sGodot.EnableRay(world, %s, %s);" % [pad, o[0], v[0]], "line": s.line})
		return true
	var change := "edited.%s%s %s %%s;" % [SETTINGS[t.name][0], "." + part if part != "" else "", s.op]
	if t.name == "collision_mask":
		ctx.lower.rays_masked = true
		change = "edited.mask = long(%s) & 0xFFFFFFFFL;" % ("%s" if s.op == "=" else "int(edited.mask) %s (%%s)" % s.op.trim_suffix("="))
	out.append({"text": pad + ctx._edited("Godot.RayCast", o[0], change, [v[0]]), "line": s.line})
	return true


# Whether an expression is a ray, asked before anything is written of it
static func _named(ctx: RefCounted, e: Dictionary) -> bool:
	while e.k == "paren":
		e = e.e
	if e.k == "binary" and e.op == "as":
		return e.r.k == "name" and e.r.id in TYPES
	if e.k == "index":
		return holds(PurrLowerVehicle._type_of(ctx, e.obj).replace("Entity:", "")) and PurrLowerVehicle._type_of(ctx, e.obj).begins_with("Array[")
	return is_ray(PurrLowerVehicle._type_of(ctx, e))


## A ray as the scene has it, for the build: `parent` the path of the body right above it, "" where that's none
static func describe(root: Node, ray: Node) -> Dictionary:
	var above := ray.get_parent() if ray != root else null
	return {"enabled": ray.enabled, "target": ray.target_position, "mask": ray.collision_mask, "areas": ray.collide_with_areas,
		"bodies": ray.collide_with_bodies, "inside": ray.hit_from_inside, "excludeParent": ray.exclude_parent,
		"parent": str(root.get_path_to(above)) if above is CollisionObject3D or above is CollisionObject2D else "",
		"unique": ray.unique_name_in_owner}


## Whether a script's text may name a node, by the last part of its path
static func may_name(script: Script, node: Node) -> bool:
	while script != null:
		if script.source_code.contains(str(node.name)):
			return true
		script = script.get_base_script()
	return false


## What code names by where its node is: what the build has a node of it as, by the types of a field that holds one
const KINDS := {"ray": ["RayCast3D", "RayCast2D", "RayCast"], "obstacle": ["NavigationObstacle3D"], "region": ["NavigationRegion3D"], "link": ["NavigationLink3D"], "tilemap": ["TileMapLayer"],
	"node": []}   # (any other, which the match has only as code names it by its path: PurrLowerNode)


## Which of those a node of a scene is; "" for any other
static func kind_of(n: Dictionary) -> String:
	for kind: String in KINDS:
		if n.has(kind):
			return kind
	return ""


## Fills each field that names its ray, its obstacle, its region or its link by where the node is (the parser's `rays` and `navs`), and
## leaves out of `nodes`, a scene's, those that no field names. `root`: what they're under, where it isn't one of them
static func link(lower: RefCounted, nodes: Array, file: String, root := {}) -> void:
	var all := ([root] if not root.is_empty() else []) + nodes
	var at := {}   # its kind: {its path: its node}
	for kind: String in KINDS:
		at[kind] = {}
	for n: Dictionary in all:
		if kind_of(n) != "":
			at[kind_of(n)][n.get("path", ".")] = n
	var named := {}
	for n: Dictionary in all:
		for holder: Dictionary in [n] + n.get("components", []):
			for c: String in lower._classes.get(holder.get("class", ""), {}).get("chain", []):
				var fields: Dictionary = lower._classes[c].fields
				for name: String in fields:
					if fields[name].has("rays") or fields[name].has("navs"):
						_fill(lower, at, holder, fields[name], name, c, file)
		for path: String in lower._linked(n):
			named[path] = true
		if n.has("sought"):
			named[n.path] = true
	settle(nodes, named, func(said: Dictionary) -> void: (lower.errors if said.severity == "error" else lower.warnings).append(said), lower.navigation, file)
	if not lower.rays_asked:
		unasked(all)


## Leaves the rays off the nodes of a scene, where the game's code asks none: the package that has them may not be there
static func unasked(nodes: Array) -> void:
	for n: Dictionary in nodes:
		n.erase("ray")


## Whether a game's own Purr asks or sets a ray, or whether a node is one: by the names packages/godot/rays.purr goes by
static func asked_in(text: String) -> bool:
	return RegEx.create_from_string("\\bGodot\\.(RayCast|RayOf|ColliderOf|EnableRay|UpdateRay)\\b").search(text) != null


## Leaves out of a scene's nodes the rays and the regions that are there only as code might name them, where it doesn't, and the
## obstacles that are in nobody's way in this match and the links that nobody goes over (PurrBuildNavigation.takes) either: what was
## under one is under what that was. A region under a node that code may free stays, as its ground goes with that (`loses`), and
## one with a script or a component of its own does, as a node like any other. `say`: takes each thing the build has to say of one,
## of those that stay or have something under them that does. `path`: the scene's file. `fixed`: the static bodies that a C# game's
## build keeps apart from `nodes`
static func settle(nodes: Array, named: Dictionary, say: Callable, navigation: RefCounted, path: String, fixed := []) -> void:
	var freed: Dictionary = PurrLowerCarried.freed(nodes, navigation.moves, navigation.classes_on, navigation.links_on) if navigation.asked and not navigation.moves.is_empty() else {}
	var all := nodes.duplicate()
	all.reverse()   # (what's under one before that one)
	for n: Dictionary in all:
		var kind := kind_of(n)
		if kind == "":
			continue
		if kind in ["obstacle", "region", "link"]:
			navigation.met(path, n, named.has(n.path))
		if not n[kind].has("asked"):
			continue
		if named.has(n.path) and n[kind].has("moved"):
			say.call(n[kind].moved)
		if kind == "region" and not named.has(n.path) and freed.has(n.path):
			n.region["loses"] = true
		var used: bool = named.has(n.path) or navigation.takes(n)
		var stays: bool = used or not n.get("pointed", false) and kind != "node"
		if stays or (nodes + fixed).any(func(other: Dictionary) -> bool: return PurrLowerCarried.up(other) == n.path):
			for one: Dictionary in n[kind].get("said", []) if not n[kind].has("loses") else []:   # (it's said of how one moves)
				say.call(one)
		if stays:
			if not used and kind in ["obstacle", "region", "link"] and not KINDS[kind].any(func(type: String) -> bool: return navigation.named.has(type)):
				n.erase(kind)   # (nothing asks for it, so the package that has it may not be there)
			continue
		nodes.erase(n)
		for other: Dictionary in nodes + fixed:
			if other.get("parent", "") == n.path and other.get("apart", {}).is_empty():
				other["apart"] = n.get("apart", {})
			for key: String in ["parent", "above", "carried"]:
				if other.get(key, "") == n.path:
					other[key] = n.get("parent", "")


static func _fill(lower: RefCounted, at: Dictionary, holder: Dictionary, field: Dictionary, name: String, cls: String, file: String) -> void:
	var found := []
	var type: String = field.type.trim_prefix("Array[").trim_suffix("]")
	var kind: String = KINDS.keys().filter(func(one: String) -> bool: return type in KINDS[one])[0]
	for path: String in field.get("rays", field.get("navs", [])):
		var to := find(at[kind], holder.get("path", "."), path)
		if to == "" and field.get("maybe", false):   # `get_node_or_null("Ladder")`: null in this scene, if another has it
			lower.unmet.get_or_add([cls, name], [field, not_found(at[kind].keys(), holder.get("path", "."), "get_node_or_null(\"%s\")" % path, file, type)])
			continue
		if to == "":
			var was: String = lower._file
			lower._file = lower._classes[cls].file
			lower._error(field.line, field.col, "PGD0130" if kind == "ray" else PurrLowerTiles.CODE if kind == "tilemap" else PurrLowerAgent.CODE,
				not_found(at[kind].keys(), holder.get("path", "."), path if path.begins_with("%") else "$" + path, file, type))
			lower._file = was
			return
		found.append(to)
	if found.is_empty():
		return
	lower.unmet[[cls, name]] = []
	if not holder.has("links"):
		holder["links"] = {}
	holder.links[name] = found if field.type.begins_with("Array") else found[0]


## The path in the scene of the ray (or another of KINDS) that `path` names from the node at `from`, "" for none. `at`: each ray's node by its path
static func find(at: Dictionary, from: String, path: String) -> String:
	var to := ""
	if not path.begins_with("%"):
		to = (from + "/" + path).simplify_path().trim_prefix("./")
		to = "." if to == "" else to
		return to if at.has(to) else ""
	for p: String in at:   # The scene's own first, a unique name being unique in the scene it was saved in
		if at[p][kind_of(at[p])].unique and p.get_file() == path.substr(1):
			to = p if to == "" or p.begins_with(from + "/") else to
	return to


## What's said of a path that names no ray of `there`, the scene's, or none of another `type`
static func not_found(there: Array, from: String, asked: String, file: String, type := "RayCast") -> String:
	if type.begins_with("Navigation") or type == PurrLowerTiles.LAYER:
		return "`%s` names no %s in %s from %s. %s" % [asked, type, file, "its root" if from == "." else from,
			"Add one there." if there.is_empty() else "The scene has %s. Name one by its path from there." % ", ".join(PackedStringArray(there.map(func(p: String) -> String: return "one at its root" if p == "." else p)))]
	return "`%s` names no RayCast in %s from %s. %s" % [asked, file, "its root" if from == "." else from,
		"Add a RayCast3D or a RayCast2D there." if there.is_empty()
		else "The scene's rays are %s. Name one by its path from there." % ", ".join(PackedStringArray(there.map(func(p: String) -> String: return "its root" if p == "." else p)))]


## The component of a ray's entity: `names` each path's variable
static func component(lower: RefCounted, ray: Dictionary, names: Dictionary) -> String:
	var its := PackedStringArray()
	if not ray.enabled:
		its.append("enabled = false")
	its.append("target = " + (lower._float2(ray.target) if ray.target is Vector2 else lower._float3(ray.target)))
	if ray.areas:
		its.append("areas = true")
	if not ray.bodies:
		its.append("bodies = false")
	if ray.inside:
		its.append("inside = true")
	if not ray.excludeParent:
		its.append("excludeParent = false")
	if names.get(ray.parent, "") != "":
		its.append("parent = " + names[ray.parent])
	return "Godot.RayCast { %s%s }" % [", ".join(its), PurrLowerLayers.raycast(int(ray.mask))]
