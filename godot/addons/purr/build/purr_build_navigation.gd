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
var _lacking := {}   # the same: [the node, its class, how that is said to have the agent it hasn't got]


## Finds the regions of the scene at `path`. `world`: where a node is, with the scene's root's own place (PurrBuild._world_of)
func read(root: Node, path: String, world: Callable) -> void:
	var found := []
	var agents := {}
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
		var region := node as NavigationRegion3D
		if region == null or not region.enabled or region.navigation_layers == 0:
			continue
		var above := []   # each node it moves with, the nearest first: [its path, its place]
		var at: Node = region
		while at is Node3D:
			above.append([str(root.get_path_to(at)), _rigid(world.call(root, at))])
			if at == root or (at as Node3D).top_level:
				break
			at = at.get_parent()
		found.append({"said": _said(root, region), "mesh": region.navigation_mesh, "place": world.call(root, region), "above": above, "top": top,
			"layers": region.navigation_layers, "travel": region.travel_cost, "enter": region.enter_cost, "joins": region.use_edge_connections})
	_regions[path] = found
	_agents[path] = agents


static func is_agent(node: Node) -> bool:
	var script := node.get_script() as Script
	return script != null and (script.resource_path.ends_with("/purr_navigation_agent_3d.gd") or script.resource_path.ends_with("/PurrNavigationAgent3D.cs"))


# An agent's settings, by the package's names, where they aren't what those start as (packages/navigation/follower.purr)
static func _agent(root: Node, node: Node) -> Dictionary:
	var its := PackedStringArray()
	var mask := int(PurrBuildAnimator._read_prop(node, "navigation_layers", "NavigationLayers", 1))
	its.append("way = Navigation.Walker { mask = %d }" % (mask if mask < 0x80000000 else mask - 0x100000000))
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
	if other:
		its.append("sight = Navigation.Sight { %s, edges = 0.0 }" % ", ".join(sees))
	return {"said": _said(root, node), "row": "%s { %s }" % [AGENT, ", ".join(its)], "placed": node.get_parent() is Node3D,
		"avoids": _setting(node, "avoidance_enabled", false), "script": (node.get_script() as Script).resource_path}


# What an agent's node has for a setting, by GDScript's name, of the type `fallback` is: C#'s has its own (`Use3DAvoidance`)
static func _setting(node: Node, name: String, fallback: Variant) -> Variant:
	return type_convert(PurrBuildAnimator._read_prop(node, name, name.to_pascal_case().replace("3d", "3D"), fallback), typeof(fallback))


# ...as purr has it: a layer mask as an int has the bits
static func _written(value: Variant) -> String:
	return PurrLower._float(value) if value is float else str(value - 0x100000000 if value is int and value >= 0x80000000 else value)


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
	for region: Dictionary in _regions.get(path, []):
		var with := ["." if made else "", region.top if made else Transform3D.IDENTITY]
		for over: Array in region.above:
			if movers.has(over[0]):
				with = over
				break
		var key: String = scene + with[0]
		if movers.has(with[0]):
			movers[with[0]]["navigation"] = key
		if not _of.has(key):
			_of[key] = []
		_of[key].append([region, with[1].affine_inverse() * region.place])


## The component of the entity that has the regions of `key`: "" where it has none, or the match's code asks none
func component(key: String) -> String:
	if not asked or not _of.has(key):
		return ""
	_used[key] = true
	return "Navigation.Surfaces { all = [Navigation.Surface { baked = Navigation.Baked.%s }] }" % _name(key) if _of[key].any(_baked) else ""


## The same of a scene's own entity, and of the root of one code makes
func of_scene(path: String) -> String:
	return component(path + "|")


func of_made(path: String) -> String:
	return component(path + "|made|.")


## The agent of the node `n` of a scene, as `settle` found it: "" where it has none, or the match's code asks none the way
func agent(n: Dictionary) -> String:
	if not walks or not _walkers.has(n.get("agent", "")):
		return ""
	_walkers[n.agent]["used"] = true
	return _walkers[n.agent].row


## What the root of a scene code makes has of all this: its regions and its agent, a component each
func of_made_root(path: String) -> PackedStringArray:
	var its := PackedStringArray([of_made(path), agent({"agent": path + "|made|."})])
	return PackedStringArray(Array(its).filter(func(one: String) -> bool: return one != ""))


static func _baked(one: Array) -> bool:
	return one[0].mesh != null and one[0].mesh.get_polygon_count() > 0


static func _name(key: String) -> String:
	return "N_%s_%d" % [RegEx.create_from_string("[^A-Za-z0-9_]").sub(key.get_slice("|", 0).get_file().get_basename(), "_", true), key.hash()]


## What's wrong with the regions the match has, as the build's diagnostics; `csharp`: a C# game's
func problems(csharp: bool) -> Array:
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
			say.call("error", key, "The %d NavigationRegion3Ds of this scene have %d different sets of Navigation Layers, Travel Cost and Enter Cost, with one for each that has an Enter Cost, and the match can have %d. Give more of them the same ones, or no Enter Cost." % [
				_of[key].size(), areas.size(), AREAS])
	# Where there's no NavigationRegion3D at all, purr says to add one: a 2D game has its regions already
	if asked and not _used.keys().any(func(key: String) -> bool: return _of[key].any(_baked)):
		for path: String in _flat:
			say.call("error", path, "%s is a NavigationRegion2D, and simulated code finds paths over NavigationRegion3Ds alone. Make a mesh of the floor in code, with y up, and ask that: Navigation.NavMesh.%s." % [
				_flat[path], "FromMesh" if csharp else "from_mesh"])
	return out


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


# What tells an area of a region from another's. Enter Cost is paid as a region is entered, so one that has it is an area alone
static func _area(region: Dictionary) -> Array:
	return [region.layers, region.travel, region.enter, region.said if region.enter > 0 else ""]


# The regions of a key as one NavMesh of purr's (compiler/src/bake_navmeshes.h)
func _mesh(key: String) -> Dictionary:
	var vertices := []
	var indices := []
	var areas := []
	var regions := []
	var costs := []
	var entering := []
	var layers := []
	var numbers := {}   # an area's number
	for one: Array in _of[key].filter(_baked):
		var region: Dictionary = one[0]
		var place: Transform3D = one[1]
		var mesh: NavigationMesh = region.mesh
		var area := _area(region)
		if not numbers.has(area):
			numbers[area] = numbers.size()
			costs.append(region.travel)
			entering.append(region.enter)
			layers.append(region.layers if region.layers < 0x80000000 else region.layers - 0x100000000)   # as an int has the bits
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
	return {"name": _name(key), "called": key.get_slice("|", 0), "agent": "", "first": true, "reach": reach, "step": reach, "regions": regions,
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
	var its := {"meshes": keys.map(_mesh), "asks": held}
	if grounds.keys().any(func(by: String) -> bool: return by == "" or on.has(by)):
		its["ground"] = true
	return PurrBuildBaked.write(source, FILE, host, "navmeshes", its if asked else {}, ["asks"])
