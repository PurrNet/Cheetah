## Plays the rig of NavigationRegion3Ds that simulated code asks (rig.tscn, the main scene of purr_godot_navigation's copy of
## the demo, its scripts GDScript's or C#'s), and holds what it was told to what Godot's own NavigationServer3D says of the
## same regions in the same scene.
extends SceneTree

const ALL := 0xffffffff
const DRY := ALL & ~(1 << 3)

var failures := PackedStringArray()
var asker: Node
var regions := []   # [the region, its bounds in the world]


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# A script's variable, by its name in GDScript or in C#
func _of(field: String) -> Variant:
	var held: Variant = asker.get(field)
	if held == null:
		held = asker.get(field.to_pascal_case())
	return asker.Listed(field.to_pascal_case()) if held == null else held


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner != null and runner.error != "":
		return _done("PurrRunner failed: " + runner.error)
	if runner == null or current_scene == null or runner.packet == null or runner.packet.tick < 90:   # (Godot's server has where the ferry stopped a little later)
		return false
	asker = current_scene.get_node("Asker")
	var map: RID = current_scene.get_viewport().find_world_3d().navigation_map
	for region: NavigationRegion3D in current_scene.find_children("*", "NavigationRegion3D", true, false):
		var bounds := AABB(region.global_transform * region.navigation_mesh.vertices[0], Vector3.ZERO)
		for at in region.navigation_mesh.vertices:
			bounds = bounds.expand(region.global_transform * at)
		regions.append([region, bounds.grow(0.1)])
	var walks: int = _of("from").size()
	if _of("statuses").size() != walks:
		return _done("it has %d answers to %d questions" % [_of("statuses").size(), walks])
	_same_walks(map, "all", ALL, _of("statuses"), _of("corners"), _of("ends"))
	_same_walks(map, "out of the mud", DRY, _of("dry_statuses"), _of("dry_corners"), _of("dry_ends"))
	_rays()
	for i in walks:
		var over: Vector3 = _of("to")[i] + Vector3.UP
		var theirs := NavigationServer3D.map_get_closest_point(map, over)
		_near(over.distance_to(_of("near")[i]), over.distance_to(theirs), 0.002, "how far the ground nearest %s is" % over)
	_is(_of("found"), walks, "how many have ground near them")
	_is(_of("early"), _of("statuses")[0], "the path as the asker spawned")
	_is(_of("none"), false, "ground of a layer no region has")
	# What the match made or moved: Godot's own regions are where their nodes are shown
	_is(_of("on_island"), 0, "the path over the island")
	_same_cost(map, "over the island", _of("island_corners"), ALL)
	if _of("island_corners").size() < 3:
		failures.append("the path over the island goes round its rock: %s" % [_of("island_corners")])
	var at: Vector3 = _of("ferry_at")
	_near(at.x, 3, 0.11, "where the ferry stopped")
	_is(_of("on_ferry"), 0, "the path over the ferry")
	_same_cost(map, "over the ferry", _of("ferry_corners"), ALL)
	_near(_of("ferry_stop").distance_to(at + Vector3(2, 1, 5)), 0, 0.01, "how far the ferry's edge is from where a ray over it stops")
	_way("over the pier", _of("pier_corners"), [Vector3(-59, 0, 1), Vector3(-58, 0, 0), Vector3(-56, 0, 0), Vector3(-55, 0, 1)])
	_way("past the toll, with the pier gone", _of("toll_corners"), [Vector3(-59, 0, 1), Vector3(-58, 0, 4), Vector3(-56, 0, 4), Vector3(-55, 0, 1)])
	return _done()


func _is(its: Variant, should: Variant, what: String) -> void:
	if its != should:
		failures.append("%s is %s, and should be %s" % [what, its, should])


func _near(its: float, should: float, by: float, what: String) -> void:
	if absf(its - should) > by:
		failures.append("%s is %s, and should be %s" % [what, its, should])


func _way(what: String, its: Array, want: Array) -> void:
	if its.size() != want.size() or range(want.size()).any(func(i: int) -> bool: return its[i].distance_to(want[i]) > 0.01):
		failures.append("the path %s is %s, and should be %s" % [what, its, want])


# The regions a place is on: more than one on the border between them
func _on(at: Vector3, layers: int, by := 0.03) -> Array:
	var on := []
	for one: Array in regions:
		if one[0].navigation_layers & layers and one[1].has_point(at) and NavigationServer3D.region_get_closest_point(one[0].get_rid(), at).distance_to(at) < by:
			on.append(one[0])
	return on


# The ground under `at` as one walking from `y` has it: [where, the regions there], [] where there's none
func _ground(at: Vector3, y: float, layers: int, by := 0.11) -> Array:
	for up in [0.0, 0.1, -0.1, 0.2, -0.2]:
		var over := Vector3(at.x, y + up, at.z)
		var on := _on(over, layers, by)
		if not on.is_empty():
			return [NavigationServer3D.region_get_closest_point(on[0].get_rid(), over), on]
	return []


# What walking a path costs: each tenth of a metre by the region it's on, and on a border by the cheaper. A path has corners
# where it turns alone, so up a ramp it's walked by the ground's own height. -1 where it leaves the ground, but for the gap
# between two regions, which is a quarter of a metre at the most
func _cost(corners: Array, layers: int) -> float:
	var cost := 0.0
	var off := 0.0
	var last: Vector3 = corners[0]
	for i in range(1, corners.size()):
		var steps := ceili(Vector2(corners[i].x - corners[i - 1].x, corners[i].z - corners[i - 1].z).length() * 10)
		for k in range(1, steps + 1):
			var at: Vector3 = corners[i - 1].lerp(corners[i], float(k) / steps)
			var ground := _ground(at, last.y, layers, 0.15)
			var now: Vector3 = Vector3(at.x, last.y if ground.is_empty() else ground[0].y, at.z)
			var length := last.distance_to(now)
			last = now
			off = 0.0 if not ground.is_empty() else off + length
			if off > 0.26:
				return -1.0
			var price := 1.0 if ground.is_empty() else INF
			for region: NavigationRegion3D in ([] if ground.is_empty() else ground[1]):
				price = minf(price, region.travel_cost)
			cost += price * length
		if absf(last.y - corners[i].y) > 0.3:
			return -1.0   # over the ground, or under it
	return cost


func _same_cost(map: RID, what: String, corners: Array, layers: int) -> Array:
	var theirs := Array(NavigationServer3D.map_get_path(map, corners[0], corners[-1], true, layers))
	var cost := _cost(corners, layers)
	var its := _cost(theirs, layers)
	if cost < 0:
		failures.append("the path %s leaves the ground: %s" % [what, corners])
	# Which way round something is the cheaper is a guess of either search
	elif its >= 0 and cost > its * 1.1 + 0.05:
		failures.append("the path %s costs %s, and Godot's %s: %s, %s" % [what, cost, its, corners, theirs])
	return [cost, its]


func _same_walks(map: RID, what: String, layers: int, statuses: Array, corners: Array, ends: Array) -> void:
	var complete := 0
	var ours := 0.0
	var godots := 0.0
	for i in statuses.size():
		var from: Vector3 = _of("from")[i]
		var to: Vector3 = _of("to")[i]
		var theirs := NavigationServer3D.map_get_path(map, from, to, true, layers)
		var nearest := INF
		for one: Array in regions:
			if one[0].navigation_layers & layers:
				nearest = minf(nearest, NavigationServer3D.region_get_closest_point(one[0].get_rid(), to).distance_to(to))
		var there := not theirs.is_empty() and theirs[-1].distance_to(to) < nearest + 0.05
		var walk := "%s, walk %d, %s to %s" % [what, i, from, to]
		_is(statuses[i], 0 if there else 1, "whether it gets there (%s)" % walk)
		if not there or statuses[i] != 0:
			continue
		complete += 1
		var costs := _same_cost(map, walk, corners.slice(0 if i == 0 else ends[i - 1], ends[i]), layers)
		ours += costs[0]
		godots += costs[1]
	print("%s: %d of %d walks get there, %.1f in all, Godot's %.1f" % [what, complete, statuses.size(), ours, godots])
	if complete < statuses.size() / 4:
		failures.append("%s: %d walks get there, too few to have tried much" % [what, complete])
	if ours > godots * 1.01:
		failures.append("%s: all the walks cost %.1f, and Godot's %.1f" % [what, ours, godots])


# Godot has no such ray. It's on the ground all the way to where it stops, and off it a step on
func _rays() -> void:
	var stopped := 0
	for i in _of("from").size():
		var from: Vector3 = _of("from")[i]
		var stop: Vector3 = _of("stops")[i]
		var to: Vector3 = _of("to")[i]
		var way := Vector3(to.x - from.x, 0, to.z - from.z).normalized()
		var length := Vector2(stop.x - from.x, stop.z - from.z).length()
		var y := from.y
		for k in range(1, int(length * 5)):
			var ground := _ground(from + way * k / 5.0, y, ALL)
			if ground.is_empty():
				failures.append("ray %d, %s to %s, goes on to %s, and is off the ground at %s" % [i, from, to, stop, from + way * k / 5.0])
				break
			y = ground[0].y
		if not _of("blocked")[i]:
			_near(length, Vector2(to.x - from.x, to.z - from.z).length(), 0.01, "how far ray %d went, which nothing stopped" % i)
			continue
		stopped += 1
		if not _on(stop + way * 0.3, ALL, 0.02).is_empty() and Vector2(to.x - stop.x, to.z - stop.z).length() > 0.3 and _on(stop + way * 0.1, ALL, 0.02).size() > 0:
			failures.append("ray %d, %s to %s, stops at %s, and the ground goes on" % [i, from, to, stop])
	if stopped < 5:
		failures.append("%d rays were stopped, too few to have met walls" % stopped)


func _done(why := "") -> bool:
	if why != "":
		failures.append(why)
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   simulated code walks the regions as Godot's own server does")
	quit(1 if not failures.is_empty() else 0)
	return true
