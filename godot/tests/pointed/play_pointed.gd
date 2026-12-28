## Plays the rig of plain nodes that simulated fields are set to (rig.tscn or rig2d.tscn, the main scene of
## purr_godot_pointed's copy of the demo, its scripts GDScript's or C#'s) and looks at it once all has moved: what the
## match read of each node's place, and where each is shown. A marker under a simulated node, under a plain node and a wall
## that code moves, under a body that fell, and in a scene code made; and an area with no script.
extends SceneTree

const AT := 200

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
	var at := func(x: float, y: float, z: float) -> Variant: return Vector2(x, y + z) * 10.0 if flat else Vector3(x, y, z)
	var by := 0.6 if flat else 0.06
	var up := -1.0 if flat else 1.0
	var gun := scene.get_node("Gun")
	for check: Array in [["fired", "Gun/Muzzle", at.call(2, 3, 0)], ["tipped", "Rail/Between/Tip", at.call(11, 1, 4)],
			["lid", "Crate/Lid", at.call(20, 3 * up, 0)], ["marked", "Ledge/Mark", at.call(40, 2, 4)],
			["zoned", "Zone", at.call(20, 3 * up, 0)]]:
		_near("Gun's `%s`" % check[0], _of(gun, check[0]), check[2], by)
		_near("%s, as shown," % check[1], scene.get_node(check[1]).global_position, check[2], by)
	_near("Rail, as shown,", scene.get_node("Rail").global_position, at.call(10, 0, 4), by)
	var spots := scene.find_children("Spot", "", true, false)
	if spots.size() != 1:
		return _done("there are %d turrets, and code made one" % spots.size())
	_near("the turret's `seen`", _of(spots[0].get_parent(), "seen"), at.call(0, 2, 60), by)
	_near("the turret's Spot, as shown,", spots[0].global_position, at.call(0, 2, 60), by)
	return _done()


func _done(why := "") -> bool:
	if why != "":
		failures.append(why)
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   plain nodes that fields are set to are in the match, where they are and shown there")
	quit(1 if not failures.is_empty() else 0)
	return true
