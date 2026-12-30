## Plays the rig of crates that code makes and asks of in the same tick (rig.tscn or rig2d.tscn, the main scene of
## purr_godot_made's copy of the demo, its scripts GDScript's or C#'s) and looks at them once they have moved: a velocity or a
## push given before a crate is added or right after, by the code that made it, by a function it was handed to, by a field that
## keeps it, by a task and by its own script; what each read back at once; what the crate's own early_spawned saw; and its layers.
extends SceneTree

const AT := 200
const MADE := 5     # the tick they're made in
const TURNED := 20  # and the one that gives the kept ones another velocity

var failures := PackedStringArray()


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# A script's variable, by its name in GDScript or in C#
static func _of(node: Node, field: String) -> Variant:
	var held: Variant = node.get(field)
	return node.get(field.to_pascal_case()) if held == null else held


func _near(what: String, is_at: Variant, should: Variant, by: float) -> void:
	if is_at == null or is_at.distance_to(should) > by:
		failures.append("%s is %s, and should be %s" % [what, is_at, should])


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null or runner.packet == null:
		return false
	if runner.error != "":
		return _done("PurrRunner failed: " + runner.error)
	if runner.packet.tick < AT:
		return false
	var scene := current_scene
	var flat := scene is Node2D
	var at := func(x: float, y: float, z := 0.0) -> Variant: return Vector2(x, y + z) * 10.0 if flat else Vector3(x, y, z)
	var by := 1.2 if flat else 0.12   # (what they go in three ticks)
	var maker := scene.get_node("Maker")
	for check: Array in [["before", at.call(1, 0)], ["after", at.call(2, 0, 1)], ["pushed", at.call(0, 0, 1)], ["stood", at.call(0, 33)],
			["walked", at.call(2, 0)], ["launched", at.call(2, 0, 1)]]:
		_near("Maker's `%s`" % check[0], _of(maker, check[0]), check[1], 0.001)
	if _of(maker, "layer") != 9:
		failures.append("Maker's `layer` is %s, and should be 9" % _of(maker, "layer"))
	if not flat:
		if _of(maker, "gauged") != 155:
			failures.append("Maker's `gauged` is %s, and should be 155" % _of(maker, "gauged"))
		var counts := scene.get_children().filter(func(n: Node) -> bool: return _of(n, "gauge") != null).map(func(n: Node) -> int: return _of(_of(n, "gauge"), "count"))
		if counts != [5]:
			failures.append("the posts' gauges count %s, and should count [5]" % [counts])
		# As far apart as Godot has them under a node twice as large, a body too: 3 of the scene's from 10 of that node's
		_near("Maker's `spread`", _of(maker, "spread"), Vector3(6, 100, 0), 0.001)
		var wide := scene.get_node("Wide").get_child(0) if scene.get_node("Wide").get_child_count() == 1 else null
		if wide == null:
			failures.append("%d nodes are under Wide, and code put 1 there" % scene.get_node("Wide").get_child_count())
		else:
			for name in ["Gauge", "Ball"]:
				_near("%s of the post under Wide" % name, wide.get_node(name).global_position, Vector3(26, 100, 0), 0.01)
	var crates := {}
	for node in scene.get_children():
		if _of(node, "kind") != null:
			crates.get_or_add(int(_of(node, "kind")), []).append(node)
	var gone := (AT - MADE) / 60.0
	var turned := (AT - TURNED) / 60.0
	# kind: [what it is, where it should be, what its early_spawned read its velocity as]
	var should := {
		1: ["given a velocity before it's added", at.call(gone, 3), at.call(1, 0)],
		2: ["given more once it's added", at.call(2 * gone, 6, gone), at.call(2, 0, 1)],
		3: ["pushed twice with 3 N·s, at 3 kg", at.call(2 * gone, 9, gone), at.call(0, 0, 1)],
		4: ["told to stand still", at.call(0, 12), at.call(0, 0)],
		5: ["kept in a field", at.call(-2 * turned, 15), at.call(0, 0)],
		6: ["off the wall's layers", at.call(4 * gone, 18), at.call(4, 0)],
		7: ["on the wall's layers", at.call(4, 21), at.call(4, 0)],
		9: ["made by a task", at.call(2 * AT / 60.0, 36), at.call(1, 0)],
		10: ["walking", at.call(2 * gone, 42), at.call(2, 0)],
		11: ["launched by its own script", at.call(2 * gone, 45, gone), at.call(2, 0, 1)],
		12: ["added beside the scene's root", at.call(gone, 57), at.call(1, 0)],
		13: ["added by a Callable", at.call(gone, 60), at.call(1, 0)],
	}
	if not flat:
		should[14] = ["added beside a made scene's root", at.call(gone, 54), at.call(1, 0)]
	for kind: int in should:
		if crates.get(kind, []).size() != 1:
			failures.append("there are %d nodes %s, and code made one" % [crates.get(kind, []).size(), should[kind][0]])
			continue
		_near("the one %s" % should[kind][0], crates[kind][0].global_position, should[kind][1], by)
		_near("what the one %s began with" % should[kind][0], _of(crates[kind][0], "began"), should[kind][2], 0.001)
	var many: Array = crates.get(8, [])
	many.sort_custom(func(a: Node, b: Node) -> bool: return a.global_position.y < b.global_position.y)
	if many.size() != 3:
		failures.append("there are %d crates of the list, and code made 3" % many.size())
	for i in many.size():
		_near("crate %d of the list" % i, many[i].global_position, at.call(2 * turned, 27 + 3 * i), by)
	return _done()


func _done(why := "") -> bool:
	if why != "":
		failures.append(why)
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   what code asks of a body in the tick that makes it is part of what it starts as")
	quit(1 if not failures.is_empty() else 0)
	return true
