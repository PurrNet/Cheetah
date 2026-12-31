## The NavMeshes baked in Godot's editor, `NavigationRegion3D`s, for simulated code that asks them (`Navigation.find_path`):
## which entity of the match has which, and purr's own file of them. And who is told the way over them, a node's
## `PurrNavigationAgent3D`, which is a component of that node's entity. Shared by the GDScript (`PurrBuild`/`PurrLower`)
## and Godot C# (`PurrBuildCSharp`) front ends.
##
## A region goes with the nearest node above it that may move in the match or leave it; every other is its scene's own, or,
## of a scene code makes, its root's. The regions of one entity are one NavMesh, joined as Godot joins them: where they
## have the same corners, and across the project's Edge Connection Margin.
@tool
class_name PurrBuildNavigation
extends RefCounted


## The file beside game.purr that purr bakes
const FILE := "navmeshes.purrbake"

## The codes of a region that can't be taken, GDScript's and Godot C#'s
const UNREAD: Array[String] = ["PGD0206", "PGC0097"]

## The most areas a NavMesh has (packages/navigation)
const AREAS := 32

## An agent's component
const AGENT := "Navigation.Follower"

## Whether simulated code asks a baked NavMesh, itself or by an agent: a match whose code doesn't has none of them
var asked := false
## Whether it asks an agent the way: a match whose code doesn't has none of those
var walks := false
## The classes whose code gives a node ground it makes (`Navigation.set_ground`), which an agent walks as it does a baked one: ""
## where any may run it, as `write`'s asks say
var grounds := {}
## The simulated classes whose code has a node's own agent, each with how it is said to, and which of them a node of the
## match is, as [node]: what `settle` holds the scenes to
var askers := {}
var classes_on: Callable
## What code does with how an agent's node goes, where a node with one has all of its `classes`: {does, classes, file, line, col,
## name, sure}. `does`: WANTS (`agent.velocity = ...`), GOES (`agent.set_velocity_forced(...)`), or HEARS, the function `name`
## of `velocity_computed`. Not `sure`: it takes more than those classes of a node, as a static function can
var velocities := []
## What of Godot's own the game's code has, by its type: a NavigationObstacle3D (or `Navigation.set_obstacle`), a NavigationRegion3D,
## a NavigationLink3D (or `Navigation.set_links`)
var named := {}
## The fields whose obstacles and links code changes, as "<Class>.<field>", what a node's fields are set to, by those names, and what
## code moves (PurrLowerCarried.moves): by which the build tells an obstacle that's sure to leave the ground it was baked into, and a
## link whose ends are where the scene has them
var changes := {}
var links_on: Callable
var moves := {}
## Whether code sets who an agent avoids, so that the scenes don't say it
var avoids_set := false
## ...and whose layers an agent walks on, by its own code or as it asks for a path
var layers_set := false
const WANTS := "wants"
const GOES := "goes"
const HEARS := "hears"

var _regions := {}   # scene: its regions, as `read` says them
var _flat := {}      # the scenes with a NavigationRegion2D: its path in the scene
var _of := {}        # "<scene>|<a node's path, "" for the scene's own>": [[region, its place from that node's]]. A made scene's: "<scene>|made|..."
var _used := {}      # the keys of what is in the match
var _agents := {}    # scene: {a node's path: its agent, as `_agent` says it}
var _walkers := {}   # "<scene>|<a node's path>" as in _of: its agent, of each that is in the match
var _on := {}        # the same: the classes on its node
var _obstacles := {} # scene: {a node's path: [its NavigationObstacle3D, as `_obstacle` says it]}
var _links := {}     # ...and the same of its NavigationLink3Ds, as `_link` says them
var _there := {}     # the scenes there without code making them: the main one and the levels
var _lacking := {}   # the same: [the node, its class, how that is said to have the agent it hasn't got]


## Finds the regions of the scene at `path`. `world`: where a node is, with the scene's root's own place (PurrBuild._world_of)
func read(root: Node, path: String, world: Callable) -> void:
	var found := []
	var agents := {}
	var obstacles := {}
	var links := {}
	_flat.erase(path)
	var top := _rigid(world.call(root, root)) if root is Node3D else Transform3D.IDENTITY
	var left: Array[Node] = [root]
	while not left.is_empty():
		var node: Node = left.pop_back()
		var children := node.get_children()
		children.reverse()
		left.append_array(children)
		if node is NavigationRegion2D and not _flat.has(path):
			_flat[path] = _said(root, node)
		if node != root and is_agent(node):
			var under := str(root.get_path_to(node.get_parent()))
			if agents.has(under):
				agents[under]["second"] = _said(root, node)
			else:
				agents[under] = _agent(root, node)
		if node is NavigationObstacle3D:
			obstacles[str(root.get_path_to(node))] = _obstacle(root, node, world)
		if node is NavigationLink3D:
			var place: Transform3D = world.call(root, node)
			links[str(root.get_path_to(node))] = {"said": _said(root, node), "its": PurrLowerObstacle.describe(node)[1], "named": false, "leaves": "",
				"ends": [place * node.start_position, place * node.end_position]}
		var region := node as NavigationRegion3D
		if region == null:
			continue
		var above := []   # each node it moves with, the nearest first: [its path, its place]
		var at: Node = region
		while at is Node3D:
			above.append([str(root.get_path_to(at)), _rigid(world.call(root, at))])
			if at == root or (at as Node3D).top_level:
				break
			at = at.get_parent()
		found.append({"path": str(root.get_path_to(region)), "on": region.enabled and region.navigation_layers != 0, "said": _said(root, region), "mesh": region.navigation_mesh, "place": world.call(root, region), "above": above, "top": top,
			"layers": region.navigation_layers, "travel": region.travel_cost, "enter": region.enter_cost, "joins": region.use_edge_connections})
	_regions[path] = found
	_agents[path] = agents
	_obstacles[path] = obstacles
	_links[path] = links


# An obstacle as the build says it. `hole`: the region that was baked with it there, and so has its hole; "" for none.
# `solid`: what it's on that was baked too, by the body or the mesh right above it. `under`: the node it goes with that has an
# agent, "" for none, and `place`: where it is from that node
static func _obstacle(root: Node, node: Node, world: Callable) -> Dictionary:
	var its := {"said": _said(root, node), "its": PurrLowerObstacle.describe(node)[1], "hole": "", "solid": "", "named": false, "leaves": "", "under": ""}
	for region: NavigationRegion3D in ([root] if root is NavigationRegion3D else []) + root.find_children("*", "NavigationRegion3D", true, false):
		if its.its.affect_navigation_mesh and its.hole == "" and _was_baked(region, node) and _has_hole(region.navigation_mesh,
				world.call(root, region).affine_inverse() * world.call(root, node), its.its):
			its.hole = _said(root, region)
			var at := node.get_parent()
			while at != null and at != region and at != root and its.solid == "":
				if at is CollisionObject3D or at is GeometryInstance3D or at.get_children().any(func(c: Node) -> bool: return c is GeometryInstance3D):
					its.solid = _said(root, at)
				at = at.get_parent()
	var over := node
	while over != root and over is Node3D and not (over as Node3D).top_level and its.under == "" and node.process_mode != Node.PROCESS_MODE_DISABLED:
		over = over.get_parent()
		if over.get_children().any(func(c: Node) -> bool: return is_agent(c)):
			its.under = str(root.get_path_to(over))
			its["place"] = _rigid(world.call(root, over)).affine_inverse() * world.call(root, node)
	return its


# Whether a region's bake reads a node (NavigationServer3D.parse_source_geometry_data): one under it, or in its group
static func _was_baked(region: NavigationRegion3D, node: Node) -> bool:
	var mesh := region.navigation_mesh
	if mesh == null or mesh.get_polygon_count() == 0:
		return false
	if mesh.geometry_source_geometry_mode == NavigationMesh.SOURCE_GEOMETRY_ROOT_NODE_CHILDREN:
		return region.is_ancestor_of(node)
	var at := node
	while at != null:
		if at.is_in_group(mesh.geometry_source_group_name):
			return true
		at = at.get_parent() if mesh.geometry_source_geometry_mode == NavigationMesh.SOURCE_GEOMETRY_GROUPS_WITH_CHILDREN else null
	return false


# An obstacle from above, at `place`
static func _outline(place: Transform3D, its: Dictionary) -> PackedVector2Array:
	var sized := place.basis.get_scale().abs()
	var outline := PackedVector2Array()
	for i in 12 if its.radius > 0.0 else 0:
		var p: Vector3 = place.origin + Vector3(cos(i * TAU / 12), 0, sin(i * TAU / 12)) * its.radius * maxf(sized.x, maxf(sized.y, sized.z))
		outline.append(Vector2(p.x, p.z))
	if outline.is_empty():
		var turned := Basis(Vector3.UP, place.basis.get_euler().y).scaled_local(sized)
		for p: Vector3 in its.vertices:
			var at := place.origin + turned * p
			outline.append(Vector2(at.x, at.z))
	return outline


# Whether a baked mesh has nothing to walk where an obstacle is, `place` of it from the region's, and has ground right outside:
# then the hole there is its own
static func _has_hole(mesh: NavigationMesh, place: Transform3D, its: Dictionary) -> bool:
	var outline := _outline(place, its)
	var inside := Geometry2D.triangulate_polygon(outline)
	if inside.is_empty():
		return false
	var floors := []   # its polygons near the obstacle, from above
	for i in mesh.get_polygon_count():
		var corners := Array(mesh.get_polygon(i)).map(func(k: int) -> Vector3: return mesh.get_vertices()[k])
		if corners.any(func(p: Vector3) -> bool: return absf(p.y - place.origin.y) < 1.5):
			floors.append(PackedVector2Array(corners.map(func(p: Vector3) -> Vector2: return Vector2(p.x, p.z))))
	var walked := func(p: Vector2) -> bool: return floors.any(func(one: PackedVector2Array) -> bool: return Geometry2D.is_point_in_polygon(p, one))
	for i in range(0, inside.size(), 3):
		if walked.call((outline[inside[i]] + outline[inside[i + 1]] + outline[inside[i + 2]]) / 3):
			return false
	var off := (0.0 if its.carve_navigation_mesh else mesh.agent_radius) + mesh.cell_size * (1.0 + mesh.edge_max_error)
	var there := 0
	var asked_ := 0
	for around: PackedVector2Array in Geometry2D.offset_polygon(outline, off):
		for i in around.size():
			var to := around[(i + 1) % around.size()]
			var steps := maxi(1, ceili(around[i].distance_to(to) / 0.25))
			for k in steps:
				asked_ += 1
				there += 1 if walked.call(around[i].lerp(to, float(k) / steps)) else 0
	return asked_ > 0 and there * 4 >= asked_


# Whether an obstacle in the scene at `path` cuts its hole where the node it goes with stands, in ground that one's agent walks.
# `here`: which scenes are in the match. (A baked region is up to half a meter above its floor)
func _undermines(path: String, its: Dictionary, here: Callable) -> bool:
	var agent_: Dictionary = _walkers.get(path + "|" + its.under, _walkers.get(path + "|made|" + its.under, {}))
	if not walks or its.under == "" or agent_.is_empty():
		return false
	var low: float = its.place.origin.y - agent_.offset
	if low > 0.1 or low + maxf(its.its.height, 0.7) < 0.6:
		return false
	var wider := [] if grounds.is_empty() else [0.0]   # how much wider the hole is than the obstacle, in each ground that's walked
	for key: String in _of.keys().filter(func(key: String) -> bool: return here.call(key.get_slice("|", 0))):
		for one: Array in _of[key].filter(_baked):
			if one[0].layers & agent_.walks:
				wider.append(0.0 if its.its.carve_navigation_mesh else one[0].mesh.agent_radius)
	return not wider.is_empty() and Geometry2D.offset_polygon(_outline(its.place, its.its), maxf(wider.max(), 0.01)).any(func(hole: PackedVector2Array) -> bool:
		return Geometry2D.is_point_in_polygon(Vector2.ZERO, hole))


## Notes an obstacle, a region or a link that code may have, of the nodes of the scene at `path`. `by_field`: whether a field is set to it
func met(path: String, n: Dictionary, by_field: bool) -> void:
	var kind := PurrLowerRay.kind_of(n)
	var its: Dictionary = {"obstacle": _obstacles, "link": _links}.get(kind, {}).get(path, {}).get(n.path, {})
	if not its.is_empty():
		its.named = by_field or not n[kind].has("asked")
		if n[kind].has("moved") and takes(n):
			its["moved"] = true


## Whether an obstacle's node is in somebody's way in this match, a link's leads somewhere, or a region's ground may go with a node
## above it, so that it's there though no code names it
func takes(n: Dictionary) -> bool:
	if n.has("region"):
		return asked and n.region.has("loses") and n.region.enabled and n.region.navigation_layers != 0
	if n.has("link"):
		return asked and PurrLowerObstacle.leads(n.link)
	return n.has("obstacle") and PurrLowerObstacle.sized(n.obstacle) and (asked and n.obstacle.affect_navigation_mesh or walks and n.obstacle.avoidance_enabled)


static func is_agent(node: Node) -> bool:
	var script := node.get_script() as Script
	return script != null and (script.resource_path.ends_with("/purr_navigation_agent_3d.gd") or script.resource_path.ends_with("/PurrNavigationAgent3D.cs"))


# An agent's settings, by the package's names, where they aren't what those start as (packages/navigation/follower.purr)
static func _agent(root: Node, node: Node) -> Dictionary:
	var its := PackedStringArray()
	var mask := int(PurrBuildAnimator._read_prop(node, "navigation_layers", "NavigationLayers", 1))
	its.append("way = Navigation.Walker { mask = %s }" % _written(mask))
	for one: Array in [["path_desired_distance", "pathDesired", 1.0], ["target_desired_distance", "targetDesired", 1.0],
			["path_max_distance", "maxDistance", 5.0], ["path_height_offset", "heightOffset", 0.0], ["avoidance_enabled", "avoids", false],
			["max_speed", "maxSpeed", 10.0], ["radius", "radius", 0.5], ["height", "height", 1.0], ["avoidance_layers", "layers", 1],
			["avoidance_priority", "priority", 1.0], ["use_3d_avoidance", "volume", false], ["keep_y_velocity", "keepsHeight", true]]:
		var value = _setting(node, one[0], one[2])
		if value != one[2]:
			its.append("%s = %s" % [one[1], _written(value)])
	# Godot's sees by other numbers than one the package makes: the struct has every field, so all of them are written
	var sees := []
	var other := false
	for one: Array in [["avoidance_mask", "mask", 1], ["neighbor_distance", "range", 50.0], ["max_neighbors", "most", 10], ["time_horizon_agents", "horizon", 1.0]]:
		var value = _setting(node, one[0], one[2])
		other = other or value != one[2]
		sees.append("%s = %s" % [one[1], _written(value)])
	var ahead: float = _setting(node, "time_horizon_obstacles", 0.0)
	return {"said": _said(root, node), "row": its, "sees": ", ".join(sees), "other": other, "ahead": ahead, "placed": node.get_parent() is Node3D,
		"avoids": _setting(node, "avoidance_enabled", false), "volume": _setting(node, "use_3d_avoidance", false), "mask": _setting(node, "avoidance_mask", 1),
		"walks": mask, "offset": _setting(node, "path_height_offset", 0.0),
		"script": (node.get_script() as Script).resource_path}


# What an agent's node has for a setting, by GDScript's name, of the type `fallback` is: C#'s has its own (`Use3DAvoidance`)
static func _setting(node: Node, name: String, fallback: Variant) -> Variant:
	return type_convert(PurrBuildAnimator._read_prop(node, name, name.to_pascal_case().replace("3d", "3D"), fallback), typeof(fallback))


# ...as purr has it: a layer mask as an int has the bits
static func _written(value: Variant) -> String:
	return PurrLower._value(value - 0x100000000 if value is int and value >= 0x80000000 else value)


static func _rigid(at: Transform3D) -> Transform3D:
	return Transform3D(Basis(at.basis.get_rotation_quaternion()), at.origin)


static func _said(root: Node, node: Node) -> String:
	return "The root" if node == root else str(root.get_path_to(node))


## Gives each node of a scene (PurrBuild.describe's, settled by PurrLowerCarried) that regions go with its key, as `navigation`.
## `root`: the root of a scene code makes, as described, which has what goes with no other
func settle(path: String, nodes: Array, root := {}) -> void:
	var made := not root.is_empty()
	var movers := {}
	for n: Dictionary in nodes:
		if n.has("goes") and not n.has("wheel") and not n.get("flat", false):
			movers[n.path] = n
	var scene := path + ("|made|" if made else "|")
	if not made:
		_there[path] = true
	for of: Dictionary in [_of, _walkers, _on, _lacking]:
		for key: String in of.keys():
			if key.begins_with(scene):
				of.erase(key)
	var agents: Dictionary = _agents.get(path, {})
	for n: Dictionary in nodes + ([root.merged({"path": "."}, true)] if made else []):
		if n.has("joint"):
			continue
		if agents.has(n.path):
			n["agent"] = scene + n.path
			_walkers[n.agent] = agents[n.path]
			_on[n.agent] = classes_on.call(n) if classes_on.is_valid() else []
			continue
		for cls: String in classes_on.call(n) if not askers.is_empty() else []:
			if askers.has(cls):
				_lacking[scene + n.path] = ["The root" if n.path == "." else n.path, cls, askers[cls]]
	var by := {}
	for n: Dictionary in nodes + ([root.merged({"path": "."}, true)] if made else []):
		if not n.has("joint") and not n.has("wheel"):
			by[n.path] = n
	_leaving(_obstacles.get(path, {}), by)
	_leaving(_links.get(path, {}), by)
	for region: Dictionary in _regions.get(path, []):
		region["switched"] = by.get(region.path, {}).has("region")
		if not region.on and not region.switched:
			continue
		var with := ["." if made else "", region.top if made else Transform3D.IDENTITY]
		for over: Array in region.above:
			# (One that code switches is its scene's as long as nothing moves it: freed, it's closed there, Godot.LoseRegion)
			if movers.has(over[0]) and not (region.switched and movers[over[0]].has("stands")):
				with = over
				break
		var key: String = scene + with[0]
		if movers.has(with[0]):
			movers[with[0]]["navigation"] = key
		if not _of.has(key):
			_of[key] = []
		_of[key].append([region, with[1].affine_inverse() * region.place])
		if region.switched:
			by[region.path].region.merge({"key": key, "on": with[0], "ground": region}, true)


## The number of the ground of a region that code switches, `its` as `settle` left it, once every scene is read: its surface's
## `index` and its `area` there, neither where nobody walks it in this match
func numbered(its: Dictionary) -> Dictionary:
	if not asked or not its.has("ground") or not _baked([its.ground]):
		return its
	var parts := _parts(its.key)
	for i in parts.size():
		var areas := []
		for one: Array in parts[i]:
			if not areas.has(_area(one[0])):
				areas.append(_area(one[0]))
			if is_same(one[0], its.ground):
				return its.merged({"index": i, "area": areas.find(_area(its.ground))})
	return its


# How each obstacle, or link, is sure to go from where the scene has it, as `leaves`, said of what does that. `by`: the scene's nodes by path
func _leaving(obstacles: Dictionary, by: Dictionary) -> void:
	for path: String in obstacles:
		obstacles[path].leaves = ""
	for n: Dictionary in by.values() if links_on.is_valid() and not changes.is_empty() else []:
		var links: Dictionary = links_on.call(n)
		for field: String in links:
			for path: String in links[field] if changes.has(field) else []:
				if obstacles.has(path):
					obstacles[path].leaves = "code changes the obstacle"
	for path: String in obstacles:
		var at := path
		while by.has(at) and obstacles[path].leaves == "":
			var n: Dictionary = by[at]
			if n.get("body", {}).get("type", "") in ["Dynamic", "Character"] or n.has("posed") or n.has("bone") \
					or classes_on.is_valid() and classes_on.call(n).any(func(cls: String) -> bool: return moves.get("itself", {}).has(cls)):
				obstacles[path].leaves = "%s moves or goes" % ("the root" if at == "." else at)
			at = PurrLowerCarried.up(n)


# The regions of a key as the surfaces they are, one but where regions for walkers of two sizes have no layer in common and the
# game has obstacles, whose holes are as much wider as those who walk that ground are
func _parts(key: String) -> Array:
	var all: Array = _of[key].filter(_baked)
	var size_of := func(one: Array) -> Vector2: return Vector2(one[0].mesh.agent_radius, one[0].mesh.agent_height)
	if all.is_empty() or all.all(func(one: Array) -> bool: return size_of.call(one) == size_of.call(all[0])) \
			or not _any_obstacle():
		return [all]
	var parts := []   # [their layers, the regions]
	for one: Array in all:
		var mine := [one[0].layers, [one]]
		for part: Array in parts.duplicate():
			if part[0] & mine[0] or size_of.call(part[1][0]) == size_of.call(one):
				parts.erase(part)
				mine = [part[0] | mine[0], part[1] + mine[1]]
		parts.append(mine)
	return parts.map(func(part: Array) -> Array: return part[1])


## The component of the entity that has the regions of `key`: "" where it has none, or the match's code asks none
func component(key: String) -> String:
	if not asked or not _of.has(key):
		return ""
	_used[key] = true
	return "Navigation.Surfaces { all = [%s] }" % ", ".join(range(_parts(key).size()).map(func(i: int) -> String:
		return "Navigation.Surface { baked = Navigation.Baked.%s }" % _name(key, i))) if _of[key].any(_baked) else ""


## The same of a scene's own entity, and of the root of one code makes
func of_scene(path: String) -> String:
	return component(path + "|")


func of_made(path: String) -> String:
	return component(path + "|made|.")


## The agent of the node `n` of a scene, as `settle` found it: "" where it has none, or the match's code asks none the way
func agent(n: Dictionary) -> String:
	if not walks or not _walkers.has(n.get("agent", "")):
		return ""
	var its: Dictionary = _walkers[n.agent]
	its["used"] = true
	var row: Array = Array(its.row)
	if its.other or its.ahead > 0.0 and _any_obstacle():
		row.append("sight = Navigation.Sight { %s, edges = 0.0%s }" % [its.sees, ", obstacles = " + _written(its.ahead) if _any_obstacle() else ""])
	return "%s { %s }" % [AGENT, ", ".join(row)]


# Whether the game has any, in a scene of the match or by its code: one without is as it was before there were any
func _any_obstacle() -> bool:
	return named.has(PurrLowerObstacle.OBSTACLE) or _obstacles.values().any(func(its: Dictionary) -> bool: return not its.is_empty())


## What the root of a scene code makes has of all this: its regions and its agent, a component each
func of_made_root(path: String) -> PackedStringArray:
	var its := PackedStringArray([of_made(path), agent({"agent": path + "|made|."})])
	return PackedStringArray(Array(its).filter(func(one: String) -> bool: return one != ""))


static func _baked(one: Array) -> bool:
	return one[0].mesh != null and one[0].mesh.get_polygon_count() > 0


static func _name(key: String, part := 0) -> String:
	return "N_%s_%d%s" % [RegEx.create_from_string("[^A-Za-z0-9_]").sub(key.get_slice("|", 0).get_file().get_basename(), "_", true), key.hash(), "" if part == 0 else "_%d" % part]


## What's wrong with the regions the match has, as the build's diagnostics; `csharp`: a C# game's; `scenes`: as `write` has it
func problems(csharp: bool, scenes: Variant = null) -> Array:
	var ours := "res://addons/purr/csharp/PurrNavigationAgent3D.cs" if csharp else "res://addons/purr/runtime/purr_navigation_agent_3d.gd"
	var out := []
	var say := func(severity: String, key: String, message: String) -> void:
		var one := {"file": key.get_slice("|", 0), "line": 0, "col": 0, "severity": severity, "code": UNREAD[1 if csharp else 0], "message": message, "notes": []}
		if not out.has(one):
			out.append(one)
	for key: String in _lacking:
		say.call("error", key, "%s has the class %s, %s, and none is right under it, so that code would never run for it. Add one to it." % _lacking[key])
	for path: String in _agents:
		for under: String in _agents[path]:
			var its: Dictionary = _agents[path][under]
			if its.script != ours:
				say.call("error", path, "%s has the script %s, which this game's %s can't use. Attach %s to it in its place, and set its fields again." % [
					its.said, its.script, "C#" if csharp else "GDScript", ours])
				continue
			if its.has("second"):
				say.call("error", path, "%s and %s are PurrNavigationAgent3Ds of one node, and a node has one in the match. Remove one of them." % [its.said, its.second])
			var in_match := _walkers.values().any(func(one: Dictionary) -> bool: return is_same(one, its))
			if not its.placed or not in_match:
				say.call("error" if in_match and walks else "warning", path, "%s is a PurrNavigationAgent3D that isn't right under a simulated Node3D, so it finds its way from nowhere. Move it right under one." % its.said)
			elif not walks:
				say.call("warning", path, "%s is a PurrNavigationAgent3D that no simulated code asks the way, so it isn't in the match. %s" % [its.said,
					"Set its TargetPosition and ask its GetNextPathPosition() in a [Simulate] method." if csharp else "Set its target_position and ask its get_next_path_position() in a function with #@simulate."])
	for key: String in _walkers:
		if walks and _walkers[key].script == ours:
			out.append_array(_unheard(key, csharp).filter(func(one: Dictionary) -> bool: return not out.has(one)))
	for key: String in _used:
		var areas := {}
		for one: Array in _of[key]:
			var region: Dictionary = one[0]
			if not _baked(one):
				say.call("warning", key, "%s has no baked NavigationMesh, so simulated code finds no path on it. Select it, press Bake NavigationMesh and save the scene, or turn its Enabled off." % region.said)
				continue
			areas[_area(region)] = true
			if region.travel < 0.001:
				say.call("error", key, "%s has a Travel Cost of %s, which is no cost to compare the other regions with. Give it one of 0.001 or more." % [region.said, region.travel])
		if areas.size() > AREAS:
			say.call("error", key, "The %d NavigationRegion3Ds of this scene have %d different sets of Navigation Layers, Travel Cost and Enter Cost, with one for each that has an Enter Cost or that code switches, and the match can have %d. Give more of them the same ones, or no Enter Cost." % [
				_of[key].size(), areas.size(), AREAS])
	out.append_array(_of_obstacles(csharp, scenes))
	out.append_array(_of_links(csharp, scenes))
	if not _used.is_empty() and PurrBuildSettings.said_of_project("navigation") != "":
		out.append({"file": "res://project.godot", "line": 0, "col": 0, "severity": "warning", "code": "PGD0092", "message": PurrBuildSettings.said_of_project("navigation"), "notes": []})
	# Where there's no NavigationRegion3D at all, purr says to add one: a 2D game has its regions already
	if asked and not _used.keys().any(func(key: String) -> bool: return _of[key].any(_baked)):
		for path: String in _flat:
			say.call("error", path, "%s is a NavigationRegion2D, and simulated code finds paths over NavigationRegion3Ds alone. Make a mesh of the floor in code, with y up, and ask that: Navigation.NavMesh.%s." % [
				_flat[path], "FromMesh" if csharp else "from_mesh"])
	return out


# What of an obstacle does nothing in this match, and the holes that stay where they were baked. Not of one that nothing here can
# spawn (`scenes`), which is there for the agents of another scene
func _of_obstacles(csharp: bool, scenes: Variant) -> Array:
	var out := []
	var here := func(path: String) -> bool: return scenes == null or _there.has(path) or scenes.has(path)
	var walkers := _walkers.keys().filter(func(key: String) -> bool:
		return (_walkers[key].has("used") or walks) and here.call(key.get_slice("|", 0))).map(func(key: String) -> Dictionary: return _walkers[key])
	for path: String in _obstacles.keys().filter(here) if asked else []:
		for its: Dictionary in _obstacles[path].values():
			var set_to: Dictionary = its.its
			var said := ""
			var cuts: bool = set_to.affect_navigation_mesh
			var avoided: bool = walks and set_to.avoidance_enabled
			if its.hole != "" and its.leaves != "":
				said = "%s was there when %s was baked, so the hole it cut is part of that ground, and stays when %s. The match cuts the hole itself: " % [its.said, its.hole, its.leaves]
				said += "bake %s again with %s out of its source geometry." % [its.hole, its.solid] if its.solid != "" \
					else "turn its Affect Navigation Mesh off, bake %s again and turn it back on." % its.hole
			elif its.named:   # (code may set the rest)
				pass
			elif not PurrLowerObstacle.sized(set_to):
				if cuts or avoided:
					said = "%s has no Radius and no three Vertices, so it's in nobody's way. Give it a Radius, or Vertices that go round something." % its.said
			elif set_to.carve_navigation_mesh and not cuts:
				said = "%s has Carve Navigation Mesh, which only says how the hole of Affect Navigation Mesh is cut, and that is off. Turn both on for a hole, or both off." % its.said
			elif cuts and _undermines(path, its, here):
				var on: String = "the root" if its.under == "." else its.under
				said = "%s cuts its hole in the ground that %s stands on, so the paths of the agent there start at the edge of that hole and lead around it. " % [its.said, on]
				said += "Turn its Affect Navigation Mesh off%s: agents that avoid go around it then, and its own doesn't. Or turn it on in simulated code while %s stands still." % [
					"" if set_to.avoidance_enabled else " and its Avoidance Enabled on", on]
			elif avoided and not cuts and set_to.use_3d_avoidance and set_to.radius <= 0.0:
				said = "%s has Vertices and Use 3D Avoidance, and only a Radius is gone around in 3D. Turn Use 3D Avoidance off, or give it a Radius." % its.said
			elif avoided and not cuts and not avoids_set:
				var mind := walkers.filter(func(one: Dictionary) -> bool: return one.avoids)
				var where := ""
				if mind.is_empty():
					where = "no agent of the match has Avoidance Enabled. Turn that on for those who are to"
				elif not mind.any(func(one: Dictionary) -> bool: return one.volume == set_to.use_3d_avoidance):
					where = "it has Use 3D Avoidance %s, and every agent that avoids has it %s. Give both the same" % (["on", "off"] if set_to.use_3d_avoidance else ["off", "on"])
				elif not mind.any(func(one: Dictionary) -> bool: return one.volume == set_to.use_3d_avoidance and one.mask & set_to.avoidance_layers):
					where = "no agent has one of its Avoidance Layers in its Avoidance Mask. Give them one"
				if where != "":
					said = "Nobody goes around %s: %s, or turn on its Affect Navigation Mesh, which cuts a hole in the ground that every path goes round." % [its.said, where]
			elif asked and not walks and set_to.avoidance_enabled and not cuts:
				said = "Nobody goes around %s: paths that code asks for go round holes in the ground alone. Turn on its Affect Navigation Mesh, which cuts one." % its.said
			if said != "":
				out.append({"file": path, "line": 0, "col": 0, "severity": "warning", "code": UNREAD[1 if csharp else 0], "message": said, "notes": []})
			if its.has("moved") and not its.named:
				out.append({"file": path, "line": 0, "col": 0, "severity": "warning", "code": UNREAD[1 if csharp else 0], "message":
					"%s is moved by an animation that the match doesn't play, so in the match it's in the way where the scene has it. Move it in a %s." % [its.said,
						"[Simulate] method" if csharp else "function with #@simulate"], "notes": []})
	return out


# The links that nobody goes over in this match, as far as the scenes tell: the match says the rest itself, 2 s after an end of
# one found no ground
func _of_links(csharp: bool, scenes: Variant) -> Array:
	var out := []
	var here := func(path: String) -> bool: return scenes == null or _there.has(path) or scenes.has(path)
	var walkers := _walkers.keys().filter(func(key: String) -> bool: return here.call(key.get_slice("|", 0))).map(func(key: String) -> Dictionary: return _walkers[key])
	var reach: float = ProjectSettings.get_setting(PurrLowerObstacle.REACH, 1.0)
	for path: String in _links.keys().filter(here) if asked else []:
		var floors: Array = _floors(path, here)
		for its: Dictionary in _links[path].values():
			var set_to: Dictionary = its.its
			var said := ""
			if not set_to.enabled:   # (as somebody wanted it. Code that turns it on may place it too, and what's wrong then the match says)
				continue
			if set_to.start_position == set_to.end_position:
				said = "%s has its Start Position and its End Position at the same place, so it leads nowhere. Move one to where it's to go." % its.said if its.leaves == "" else ""
			elif set_to.navigation_layers == 0:
				said = "%s has no Navigation Layers, so nobody goes over it. Give it one, or turn its Enabled off." % its.said if not its.named else ""
			elif not its.named and not layers_set and not walkers.is_empty() and not walkers.any(func(one: Dictionary) -> bool: return one.walks & set_to.navigation_layers):
				said = "Nobody goes over %s: no agent has one of its Navigation Layers. Give both the same one." % its.said
			elif its.leaves == "" and not floors.is_empty():
				var far := PackedStringArray()
				for i in 2:
					var off := _distance(floors, its.ends[i], reach)
					if off > reach:
						far.append("its %s Position is %.2f m from the nearest ground" % [["Start", "End"][i], off])
				if not far.is_empty():
					said = "Nobody goes over %s: %s. An end joins ground within %s m of it (Navigation > 3D > Default Link Connection Radius in the Project Settings). Move it there." % [
						its.said, " and ".join(far), str(snappedf(reach, 0.01))]
			if said != "":
				out.append({"file": path, "line": 0, "col": 0, "severity": "warning", "code": UNREAD[1 if csharp else 0], "message": said, "notes": []})
			if its.has("moved") and not its.named:
				out.append({"file": path, "line": 0, "col": 0, "severity": "warning", "code": UNREAD[1 if csharp else 0], "message":
					"%s is moved by an animation that the match doesn't play, so in the match it's where the scene has it. Move it in a %s." % [its.said,
						"[Simulate] method" if csharp else "function with #@simulate"], "notes": []})
	return out


# The polygons of all the ground a link of the scene at `path` can join, where that's known: ground that code makes or moves, or a
# scene that's put in anywhere, could be at any end. Each: [what's round it, its corners], in the world
func _floors(path: String, here: Callable) -> Array:
	if not grounds.is_empty() or not _there.has(path) or _of.keys().any(func(key: String) -> bool:
			return key != path + "|" and here.call(key.get_slice("|", 0)) and _of[key].any(_baked) and (key.begins_with(path + "|") or not _there.has(key.get_slice("|", 0)))):
		return []
	var out := []
	for one: Array in _of.get(path + "|", []).filter(_baked):
		var corners: PackedVector3Array = one[1] * one[0].mesh.get_vertices()
		for i: int in one[0].mesh.get_polygon_count():
			var its := PackedVector3Array(Array(one[0].mesh.get_polygon(i)).map(func(k: int) -> Vector3: return corners[k]))
			var box := AABB(its[0], Vector3.ZERO)
			for p in its:
				box = box.expand(p)
			out.append([box, its])
	return out


# How far a place is from the nearest of those: any that's near enough will do
static func _distance(floors: Array, p: Vector3, enough: float) -> float:
	var best := INF
	for one: Array in floors:
		var box: AABB = one[0]
		if p.distance_to(p.clamp(box.position, box.end)) >= best:
			continue
		var its: PackedVector3Array = one[1]
		for k in range(2, its.size()):
			best = minf(best, p.distance_to(_nearest_in(p, its[0], its[k - 1], its[k])))
		if best <= enough:
			break
	return best


# The point of a triangle nearest a place
static func _nearest_in(p: Vector3, a: Vector3, b: Vector3, c: Vector3) -> Vector3:
	var up := (b - a).cross(c - a)
	if up.length_squared() > 0.0:
		var on := Plane(up.normalized(), a).project(p)
		if up.dot((b - a).cross(on - a)) >= 0.0 and up.dot((c - b).cross(on - b)) >= 0.0 and up.dot((a - c).cross(on - c)) >= 0.0:
			return on
	var best := a
	for edge: Array in [[a, b], [b, c], [c, a]]:
		var on := Geometry3D.get_closest_point_to_segment(p, edge[0], edge[1])
		if on.distance_squared_to(p) < best.distance_squared_to(p):
			best = on
	return best


# What's wrong with how the node of the agent of `key` goes: told to an agent whose code nobody hears, or the other way round
func _unheard(key: String, csharp: bool) -> Array:
	var its: Dictionary = _walkers[key]
	var code: String = UNREAD[1 if csharp else 0]
	var of := func(does: String) -> Array:
		return velocities.filter(func(one: Dictionary) -> bool: return one.does == does and one.classes.all(func(cls: String) -> bool: return cls in _on[key]))
	var wants: Array = of.call(WANTS)
	var hears: Array = of.call(HEARS)
	if hears.is_empty() and not wants.is_empty():
		return wants.filter(func(one: Dictionary) -> bool: return one.sure).map(func(one: Dictionary) -> Dictionary:
			return _at(one, "error", code, ("This says how the agent's node wants to go, and nothing hears how it's to, so it never moves. Move it in a method for that: "
				+ "`[On<Events.VelocityComputed>] void Safe(Events.VelocityComputed e)`, by `e.SafeVelocity`. Where other code moves it already, write `SetVelocityForced(...)` here, which only tells the other agents.") if csharp
				else ("This says how the agent's node wants to go, and nothing hears how it's to, so it never moves. Move it in a function for that: `#@on(agent.velocity_computed)` above "
				+ "`func _on_velocity_computed(safe_velocity: Vector3) -> void:`. Where other code moves it already, write `agent.set_velocity_forced(...)` here, which only tells the other agents.")))
	if not wants.is_empty() or not of.call(GOES).is_empty():
		return []
	if not its.avoids:
		return hears.map(func(one: Dictionary) -> Dictionary:
			return _at(one, "warning", code, "Nothing runs `%s`: no simulated code says how the agent's node wants to go. Set the agent's `%s` in a %s." % [
				one.name, "Velocity" if csharp else "velocity", "[Simulate] method" if csharp else "function with #@simulate"]))
	return [_at({"file": key.get_slice("|", 0), "line": 0, "col": 0}, "warning", code,
		("%s has Avoidance Enabled, and no simulated code says how it goes, so it goes around nobody and the others take it to stand still. "
			+ ("Set its Velocity in a [Simulate] method and move the node in an [On<Events.VelocityComputed>] one, or call its SetVelocityForced()." if csharp
			else "Set its velocity in a function with #@simulate and move the node in one with #@on(agent.velocity_computed), or call its set_velocity_forced().")) % its.said)]


static func _at(one: Dictionary, severity: String, code: String, message: String) -> Dictionary:
	return {"file": one.file, "line": one.line, "col": one.col, "severity": severity, "code": code, "message": message, "notes": []}


# What tells an area of a region from another's. Enter Cost is paid as a region is entered, so one that has it is an area alone,
# and so is one that code switches
static func _area(region: Dictionary) -> Array:
	return [region.layers, region.travel, region.enter, region.said if region.enter > 0 or region.get("switched", false) else ""]


# The regions of part `at` of a key, `its`, as one NavMesh of purr's (compiler/src/bake_navmeshes.h)
func _mesh(key: String, its: Array, at_part: int) -> Dictionary:
	var vertices := []
	var indices := []
	var areas := []
	var regions := []
	var costs := []
	var entering := []
	var layers := []
	var numbers := {}   # an area's number
	var size := Vector2.ZERO   # of who walks it
	for one: Array in its:
		var region: Dictionary = one[0]
		var place: Transform3D = one[1]
		var mesh: NavigationMesh = region.mesh
		var area := _area(region)
		if not numbers.has(area):
			numbers[area] = numbers.size()
			costs.append(region.travel)
			entering.append(region.enter)
			layers.append(0 if not region.on else region.layers if region.layers < 0x80000000 else region.layers - 0x100000000)   # as an int has the bits
		size = size.max(Vector2(mesh.agent_radius, mesh.agent_height))
		var first := vertices.size() / 3
		for corner in mesh.get_vertices():
			var at := place * corner
			vertices.append_array([at.x, at.y, at.z])
		var before := areas.size()
		for i in mesh.get_polygon_count():
			var corners := mesh.get_polygon(i)
			for k in range(2, corners.size()):
				indices.append_array([first + corners[0], first + corners[k - 1], first + corners[k]])
				areas.append(numbers[area])
		regions.append({"triangles": areas.size() - before, "apart": not region.joins})
	var reach: float = ProjectSettings.get_setting("navigation/3d/default_edge_connection_margin", 0.25) \
		if ProjectSettings.get_setting("navigation/3d/use_edge_connections", true) else 0.0
	return {"name": _name(key, at_part), "called": key.get_slice("|", 0), "agent": "", "first": true, "radius": size.x, "height": size.y, "reach": reach, "step": reach, "regions": regions,
		"vertices": vertices, "indices": indices, "areas": areas, "costs": costs, "entering": entering, "layers": layers}


## Writes the NavMeshes the match has beside `source`'s game.purr. `host`: the front end's id. `asks`: where the game's code
## asks a baked one, {said, agent, at, class}, the last the class whose code that is, or "" for a function any may call. `on`:
## the classes the nodes of the match's scenes are, each with those it extends, true for one that's there for sure. A script on
## none of them never runs in this match (the project's other scenes have it), so what it asks is held to nothing. The match's
## agents ask it too, all the one NavMesh, so the first says it for the rest; where code gives a node ground, one may be of
## that. `scenes`: the same of the scenes code makes, by path, null where each that was read is there. What went wrong, or ""
func write(source: String, host: String, asks: Array, on: Dictionary, scenes: Variant = null) -> String:
	var keys := _used.keys().filter(func(key: String) -> bool: return _of[key].any(_baked))
	keys.sort()
	var held := asks.filter(func(ask: Dictionary) -> bool: return ask["class"] == "" or on.has(ask["class"])).map(
		func(ask: Dictionary) -> Dictionary: return {"said": ask.said, "agent": ask.agent, "at": ask.at, "anyone": not on.get(ask["class"], false)})
	# Whether each is there for sure: the main scene and the levels are, which `scenes` doesn't say
	var surely := func(key: String) -> bool: return scenes == null or "|made|" not in key or scenes.get(key.get_slice("|", 0), false)
	var walkers := _walkers.keys().filter(func(key: String) -> bool:
		return _walkers[key].has("used") and (surely.call(key) or scenes.has(key.get_slice("|", 0))))
	walkers = walkers.filter(surely) + walkers.filter(func(key: String) -> bool: return not surely.call(key))
	if not walkers.is_empty():
		held.append({"said": "%s is a PurrNavigationAgent3D that" % _walkers[walkers[0]].said, "agent": "", "at": walkers[0].get_slice("|", 0), "anyone": not surely.call(walkers[0]), "walks": true})
	var meshes := []
	for key: String in keys:
		var parts := _parts(key)
		for i in parts.size():
			meshes.append(_mesh(key, parts[i], i))
	var its := {"meshes": meshes, "asks": held}
	if grounds.keys().any(func(by: String) -> bool: return by == "" or on.has(by)):
		its["ground"] = true
	return PurrBuildBaked.write(source, FILE, host, "navmeshes", its if asked else {}, ["asks"])
