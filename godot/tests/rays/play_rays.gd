## Plays the rig of RayCast nodes that simulated code asks (rig.tscn or rig2d.tscn, the main scene of purr_godot_rays's copy
## of the demo, its scripts GDScript's or C#'s) and looks at what each met: by itself, at once, after a move of the same tick,
## past its own body and on it, by a mask, an area, from inside, off, on a scaled mount and in a scene code made.
extends SceneTree

const AT := 100

var failures := PackedStringArray()
var at_first: Variant = null
var apart := 0.0
var falls := 0


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# A script's variable, by its name in GDScript or in C#
static func _of(node: Node, field: String) -> Variant:
	var held: Variant = node.get(field)
	return node.get(field.to_pascal_case()) if held == null else held


func _is(node: Node, field: String, should: Variant, by := 0.0) -> void:
	var its: Variant = _of(node, field)
	if its == null or (its.distance_to(should) > by if by > 0.0 else its != should):
		failures.append("%s's `%s` is %s, and should be %s" % [node.name, field, its, should])


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner != null and runner.error != "":
		return _done("PurrRunner failed: " + runner.error)
	if runner == null or current_scene == null or runner.packet == null:
		return false
	# Each frame of the fall, a ray's node is where the scene has it on its body
	var body := current_scene.get_node("Prober")
	var ray := body.get_node("Through")
	if at_first == null:
		at_first = ray.position
	apart = maxf(apart, (ray.global_position - body.global_position).distance_to(at_first))
	falls += 1 if runner.packet.tick > 45 else 0
	if runner.packet.tick < AT:
		return false
	if falls < 20 or apart > 0.001:
		failures.append("the ray's node was %s from its place on its body, in %d frames of the fall" % [apart, falls])
	var scene := current_scene
	var flat := scene is Node2D
	var by := 0.2 if flat else 0.02
	var prober := scene.get_node("Prober")
	var want := {"fell": Vector2(0, 0), "fell_normal": Vector2(0, -1), "stale": Vector2(0, 0), "moved": Vector2(200, -20),
			"kept": Vector2(200, -20), "through": Vector2(0, 0), "own": Vector2(0, -25), "far": Vector2(55, -20), "near": Vector2(25, -20),
			"side": Vector2(-25, -20), "zone": Vector2(-45, -20), "caught_at": Vector2(200, -20), "within_normal": Vector2.ZERO,
			"asked_past": Vector2(0, 1000), "asked_within": Vector2(0, 5), "asked_normal": Vector2.ZERO} if flat else {
		"fell": Vector3(0, 0, 0), "fell_normal": Vector3(0, 1, 0), "stale": Vector3(0, 0, 0), "moved": Vector3(20, 2, 0),
			"kept": Vector3(20, 2, 0), "through": Vector3(0, 0, 0), "own": Vector3(0, 2.5, 0), "far": Vector3(0, 2, -5.5), "near": Vector3(0, 2, -2.5),
			"side": Vector3(-2.5, 2, 0), "zone": Vector3(-4.5, 2, 0), "caught_at": Vector3(20, 2, 0), "within_normal": Vector3.ZERO}
	for field: String in want:
		_is(prober, field, want[field], by)
	for field: Array in [["fell_on_floor", true], ["zone_is_met", true], ["own_is_self", true],["short", false], ["outside", false], ["within", true], ["was_off", false], ["forced", true],
			["turned_off", false]]:
		_is(prober, field[0], field[1])
	if _of(prober, "looks") < 40:
		failures.append("the rays of the list met something %d times" % _of(prober, "looks"))
	_is(scene.get_node("Gun"), "seen", Vector2(25, 520) if flat else Vector3(-2.5, 1, 8), by)
	var rays := scene.find_children("Under", "", true, false)
	if rays.size() != 1:
		return _done("there are %d drones, and code made one" % rays.size())
	_is(rays[0].get_parent(), "below", Vector2(0, 1000) if flat else Vector3(0, 0, 60), by)
	return _done()


func _done(why := "") -> bool:
	if why != "":
		failures.append(why)
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   RayCast nodes meet what Godot's would, by themselves and when asked")
	quit(1 if not failures.is_empty() else 0)
	return true
