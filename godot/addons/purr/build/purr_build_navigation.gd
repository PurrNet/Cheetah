## The NavMeshes baked in Godot's editor, `NavigationRegion3D`s, for simulated code that asks them (`Navigation.find_path`):
## which entity of the match has which, and purr's own file of them. Shared by the GDScript (`PurrBuild`/`PurrLower`) and
## Godot C# (`PurrBuildCSharp`) front ends.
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

## Whether simulated code asks a baked NavMesh: a match whose code doesn't has none of them
var asked := false

var _regions := {}   # scene: its regions, as `read` says them
var _flat := {}      # the scenes with a NavigationRegion2D: its path in the scene
var _of := {}        # "<scene>|<a node's path, "" for the scene's own>": [[region, its place from that node's]]. A made scene's: "<scene>|made|..."
var _used := {}      # the keys of what is in the match


## Finds the regions of the scene at `path`. `world`: where a node is, with the scene's root's own place (PurrBuild._world_of)
func read(root: Node, path: String, world: Callable) -> void:
	var found := []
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


static func _rigid(at: Transform3D) -> Transform3D:
	return Transform3D(Basis(at.basis.get_rotation_quaternion()), at.origin)


static func _said(root: Node, node: Node) -> String:
	return "The root" if node == root else str(root.get_path_to(node))


## Gives each node of a scene (PurrBuild.describe's, settled by PurrLowerCarried) that regions go with its key, as `navigation`.
## `made`: code makes the scene, whose root has what goes with no other
func settle(path: String, nodes: Array, made := false) -> void:
	var movers := {}
	for n: Dictionary in nodes:
		if n.has("goes") and not n.has("wheel") and not n.get("flat", false):
			movers[n.path] = n
	var scene := path + ("|made|" if made else "|")
	for key: String in _of.keys():
		if key.begins_with(scene):
			_of.erase(key)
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


static func _baked(one: Array) -> bool:
	return one[0].mesh != null and one[0].mesh.get_polygon_count() > 0


static func _name(key: String) -> String:
	return "N_%s_%d" % [RegEx.create_from_string("[^A-Za-z0-9_]").sub(key.get_slice("|", 0).get_file().get_basename(), "_", true), key.hash()]


## What's wrong with the regions the match has, as the build's diagnostics; `csharp`: a C# game's
func problems(csharp: bool) -> Array:
	var out := []
	var say := func(severity: String, key: String, message: String) -> void:
		var one := {"file": key.get_slice("|", 0), "line": 0, "col": 0, "severity": severity, "code": UNREAD[1 if csharp else 0], "message": message, "notes": []}
		if not out.has(one):
			out.append(one)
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
## the classes the nodes of the match's scenes are, each with those it extends. A script on none of them never runs in this
## match (the project's other scenes have it), so what it asks is held to nothing. What went wrong, or ""
func write(source: String, host: String, asks: Array, on: Dictionary) -> String:
	var keys := _used.keys().filter(func(key: String) -> bool: return _of[key].any(_baked))
	keys.sort()
	var held := asks.filter(func(ask: Dictionary) -> bool: return ask["class"] == "" or on.has(ask["class"])).map(
		func(ask: Dictionary) -> Dictionary: return {"said": ask.said, "agent": ask.agent, "at": ask.at, "anyone": ask["class"] == ""})
	return PurrBuildBaked.write(source, FILE, host, "navmeshes", {"meshes": keys.map(_mesh), "asks": held} if asked else {}, ["asks"])
