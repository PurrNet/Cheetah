## Plays rig.tscn, a 2D game in GDScript or C#: a simulated node under a body goes where the body goes, in the main scene
## and in one code makes, and what is under that one goes when it does.
extends SceneTree

var failed := 0
var looked := false


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if not current_scene or not runner or not runner.packet:
		return false
	if not looked and runner.packet.tick >= 30:
		looked = true
		# Once this frame's nodes ran: before, Godot's physics may have written a body's older place back
		create_timer(0.0).timeout.connect(_look)
	if runner.packet.tick < 60:
		return false
	_is(current_scene.get_node("Maker"), "guns", 2)
	_is(current_scene.get_node("Maker"), "wheels", 0)
	if not current_scene.get_node("Car").get_script() is GDScript:
		_is(current_scene.get_node("Car"), "held_ticks", 5)
		_is(current_scene.get_node("Car"), "resumed", 1)
		_struck(current_scene.get_node("Hammer"))
	if failed == 0:
		print("passed: 2D nodes under a body, in the main scene and in one code makes")
	quit(1 if failed else 0)
	return false


func _look() -> void:
	if current_scene.get_node("Maker").get_script() is GDScript:
		_is(current_scene.get_node("Maker"), "placements", 1)
	_gun(current_scene.get_node("Car/Gun"), 4, Vector2(20, 0))
	_is(current_scene.get_node("Maker"), "guns", 3)
	_is(current_scene.get_node("Maker"), "wheels", 1)
	var wheels := root.find_children("Wheel", "", true, false)
	if wheels.size() != 1:
		return _fail("one Wheel should be shown, and %d are" % wheels.size())
	for body: RigidBody2D in [current_scene.get_node("Car"), wheels[0].get_parent(), wheels[0]]:
		if not body.freeze or body.freeze_mode != RigidBody2D.FREEZE_MODE_STATIC:
			_fail("%s should stay frozen in static mode after entering the tree" % body.get_path())
	_gun(wheels[0].get_node("../Gun"), 6, Vector2(0, 20))
	# A gun made with no body to be under, where code put it
	var alone := root.find_children("*", "Node2D", true, false).filter(func(n: Node) -> bool: return (n as Node2D).global_position.is_equal_approx(Vector2(300, 400)))
	if alone.size() != 1 or _value(alone[0], "rounds") != 2:
		_fail("a gun with 2 rounds should be shown at (300, 400), and these are: %s" % [alone])
	var at: Vector2 = _value(wheels[0], "at")
	if at.distance_to(Vector2(0, 1100)) > 0.01:
		_fail("the wheel under the made car should be at (0, 1100), and is at %s" % at)
	if (wheels[0] as Node2D).global_position.distance_to(at) > 0.01:
		_fail("the wheel's node should be shown at %s, and is at %s" % [at, (wheels[0] as Node2D).global_position])


# A body thrown down at 600 pixels a second at a wall with no script: the match and this machine hear one hit, at its top
func _struck(hammer: Node) -> void:
	for field in ["Hits", "Heard", "Confirmed"]:
		_is(hammer, field, 1)
	for field in ["Speed", "Point", "Normal"]:
		if hammer.get(field) != hammer.get("Heard" + field):
			_fail("%s is %s in the match and %s on this machine" % [field, hammer.get(field), hammer.get("Heard" + field)])
	_is(hammer, "HeardOf", "Anvil")
	var point: Vector2 = hammer.get("Point")
	if absf(hammer.get("Speed") - 600.0) > 20.0:
		_fail("Hammer should have hit at 600 pixels a second, and hit at %f" % hammer.get("Speed"))
	if absf(point.y + 10.0) > 3.0 or absf(point.x + 2000.0) > 11.0 or not (hammer.get("Normal") as Vector2).is_equal_approx(Vector2.DOWN):
		_fail("Hammer should have hit the wall's top, which is down from it: at %s, toward %s" % [point, hammer.get("Normal")])


func _gun(gun: Node, rounds: int, away: Vector2) -> void:
	# Both callbacks on the gun, early alone on the car. Their Inspector references form a cycle.
	if gun.get_script() is GDScript:
		_is(gun.get_parent(), "beginnings", 1)
		_is(gun, "beginnings", 1)
		_is(gun, "placements", 1)
		_is(gun, "saved_rounds", rounds)
		_is(gun, "rounds_at_placement", rounds)
		if not gun.get("linked_at_placement"):
			_fail("%s had no holder at spawned" % gun.get_path())
	# (What it holds moves a pixel a tick, before or after it looks)
	if _value(gun, "shots") != rounds or (_value(gun, "away") as Vector2).distance_to(away) > 1.5:
		_fail("%s should have %d shots, %s from its holder, and has %s, %s from it" % [gun.get_path(), rounds, away, _value(gun, "shots"), _value(gun, "away")])
	var shown := (gun as Node2D).global_position - (gun.get_parent() as Node2D).global_position
	if shown.distance_to(away) > 3.0:
		_fail("%s should be shown %s from its parent, and is %s from it" % [gun.get_path(), away, shown])


# A C# script's field is named in its language's case
func _value(node: Node, field: String) -> Variant:
	return node.get(field) if field in node else node.get(field.to_pascal_case())


func _is(node: Node, field: String, wanted: Variant) -> void:
	if _value(node, field) != wanted:
		_fail("%s's %s should be %s, and is %s" % [node.name, field, wanted, _value(node, field)])


func _fail(why: String) -> void:
	failed += 1
	printerr("FAIL: " + why)
