## Plays the rig whose code finds nodes by their paths (rig.tscn, the main scene of purr_godot_paths' copy of the demo): from
## its own node, and, for a node that code made, from the scene's root. Then the match goes on to a second scene (two.tscn),
## whose root has another node by one path and none by the other.
extends SceneTree

const AT := 60
const LATER := 240

var failures := PackedStringArray()
var first := false


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# A script's variable, by its name in GDScript or in C#
static func _of(node: Node, field: String) -> Variant:
	var held: Variant = node.get(field)
	return node.get(field.to_pascal_case()) if held == null else held


func _check(what: String, got: Variant, want: Variant) -> void:
	if not (got is Vector3 and got.is_equal_approx(want)) and got != want:
		failures.append("%s is %s, and should be %s" % [what, got, want])


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null or runner.packet == null:
		return false
	if runner.error != "":
		return _done("PurrRunner failed: " + runner.error)
	if runner.packet.tick >= AT and not first:
		first = true
		var lever := current_scene.get_node("Lever")
		_check("the door's `turns`", _of(current_scene.get_node("Door"), "turns"), 6)
		_check("the latch's `keys`", _of(current_scene.get_node("Door/Latch"), "keys"), 0)
		_check("the lever's `left`", _of(lever, "left"), 0)
		_check("the lever's `seen`", _of(lever, "seen"), Vector3(1, 2, 5))
		_check("the lever's `second`", _of(lever, "second"), Vector3(1, 2, 5))
		_check("the lever's `under`", _of(lever, "under"), Vector3(1, 3, 0))
		_check("the first maker's `alone`", _of(current_scene.get_node("Maker"), "alone"), false)
		_check("Spot, as shown,", current_scene.get_node("Spot").global_position, Vector3(1, 2, 5))
		_hero("the first scene's hero", 11, Vector3(4, 5, 0), false, Vector3(7, 0, 0))
	if runner.packet.tick < LATER:
		return false
	_check("the scene shown", str(current_scene.name), "Two")
	_check("whether the second scene's latch is shown its `ticks`", _of(current_scene.get_node("Center/Latch"), "ticks") > 10, true)
	_check("the second maker's `alone`", _of(current_scene.get_node("Maker"), "alone"), true)
	_hero("the second scene's hero", 22, Vector3.ZERO, true, Vector3(0, 0, 9))
	return _done()


func _hero(what: String, number: int, mark: Vector3, unmarked: bool, at: Vector3) -> void:
	var heroes := root.find_children("*", "Node3D", true, false).filter(func(n: Node) -> bool: return n.scene_file_path == "res://tests/paths/hero.tscn")
	_check("how many heroes there are", heroes.size(), 1)
	if heroes.size() != 1:
		return
	_check(what + "'s `number`", _of(heroes[0], "number"), number)
	_check(what + "'s `mark`", _of(heroes[0], "mark"), mark)
	_check(what + "'s `unmarked`", _of(heroes[0], "unmarked"), unmarked)
	_check(what + "'s place", heroes[0].position, at)
	_check("whether %s is at its center each tick" % what, _of(current_scene.get_node("Center"), "met") > 10, true)


func _done(why := "") -> bool:
	if why != "":
		failures.append(why)
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   code finds nodes by their paths, from its own node and from the scene's root")
	quit(1 if not failures.is_empty() else 0)
	return true
