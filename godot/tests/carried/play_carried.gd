## Plays the rig of bodies under nodes that move (rig.tscn or rig2d.tscn, the main scene of purr_godot_carried's copy of the
## demo, its scripts GDScript's or C#'s) and looks at chosen ticks: a ball falls from where a body was and lands where the
## node above it took it, each node is shown there and at its size, a deck under a cart that code makes takes its rider
## along, and an area under a character meets what the character passes.
extends SceneTree

var failures := PackedStringArray()
var last := 0
var most := 0   # the last tick looked at
var checks := []   # [tick, what should be, Callable(scene) -> bool, Callable(scene) -> what was]


func _initialize() -> void:
	var main: String = ProjectSettings.get_setting("application/run/main_scene")
	if "2d" in main:
		_flat()
	else:
		_deep()
	for c: Array in checks:
		most = maxi(most, c[0])
	change_scene_to_file(main)


# A node's place on the screen, or its scale there, within `by` of what it should be
func _near(tick: int, path: String, place: Variant, by: float, why: String, scale := false) -> void:
	var now := func(scene: Node) -> Variant:
		var n := _node(scene, path)
		return null if n == null else n.global_transform.basis.get_scale() if scale and n is Node3D else n.global_scale if scale else n.global_position
	checks.append([tick, "%s: %s %s %s" % [why, path, "sized" if scale else "at", place],
		func(scene: Node) -> bool: return now.call(scene) != null and now.call(scene).distance_to(place) < by,
		func(scene: Node) -> String: return str(now.call(scene))])


func _past(tick: int, path: String, axis: String, low: float, high: float, why: String) -> void:
	checks.append([tick, "%s: %s's %s between %s and %s" % [why, path, axis, low, high],
		func(scene: Node) -> bool: return _node(scene, path) != null and _node(scene, path).global_position[axis] > low and _node(scene, path).global_position[axis] < high,
		func(scene: Node) -> String: return str(_node(scene, path).global_position if _node(scene, path) else null)])


func _turned(tick: int, path: String, by: float) -> void:
	var now := func(scene: Node) -> float:
		var n := _node(scene, path)
		return n.global_rotation.y if n is Node3D else n.global_rotation
	checks.append([tick, "%s turned by %s" % [path, by], func(scene: Node) -> bool: return absf(now.call(scene) - by) < 0.02,
		func(scene: Node) -> String: return str(now.call(scene))])


# One of the scene's, or under the cart code makes
static func _node(scene: Node, path: String) -> Node:
	if path.begins_with("Cart"):
		for n in scene.get_children():
			if n.has_node("Tray"):
				return n.get_node(NodePath(path.trim_prefix("Cart").trim_prefix("/")) if path != "Cart" else ^".")
	return scene.get_node_or_null(path)


func _deep() -> void:
	_near(28, "OnDoor", Vector3(2, 1, 0), 0.1, "it stands on the door")
	_past(100, "OnDoor", "y", -1000.0, -1.0, "the door turned away from under it")
	_near(100, "OverDoor", Vector3(0, 1, -2), 0.1, "it landed where the door is")
	_near(40, "Pivot/Arm/Door", Vector3(0, 0, -2), 0.01, "a wall under a plain node under what turns")
	_near(100, "OnApart", Vector3(-2, 1, 0), 0.1, "Top Level, so it doesn't turn")
	_near(28, "OnBlock", Vector3(0, 0.75, 20), 0.1, "it stands on the block")
	_near(100, "OnBlock", Vector3(0, 1, 20), 0.1, "the block grew under it")
	_near(120, "OverOther", Vector3(6, 1.5, 20), 0.6, "the block's second shape grew and went out")
	_near(120, "OverLift", Vector3(0, 1.5, 26), 0.1, "a platform under what grows")
	_near(60, "Grower/Block", Vector3(2, 1, 2), 0.01, "as it's shown", true)
	_near(60, "Grower/Lift", Vector3(2, 2, 2), 0.01, "as it's shown", true)
	_near(60, "Grower/Lift", Vector3(0, 0, 26), 0.01, "as it's shown")
	_near(40, "Wall", Vector3(0, 0, 44), 0.01, "a wall code moves, as it's shown")
	_near(100, "OverWall", Vector3(0, 1, 44), 0.1, "it landed on the wall")
	_near(100, "OverGround", Vector3(3, 0.5, 44), 0.1, "it landed on the wall's height map")
	_near(100, "OverField", Vector3(1.7, 0.5, 10), 0.1, "a height map that grew and went out")
	_near(40, "Slab/Holder/Side", Vector3(13, 0, 44), 0.01, "a wall under a platform code moves")
	_near(100, "OverSide", Vector3(13, 1, 44), 0.1, "it landed on that wall")
	_past(200, "Cart", "x", 5.0, 5.6, "the cart drives")
	_past(200, "Cart/Tray", "x", 5.0, 5.6, "its tray with it")
	_past(200, "Pushed", "x", 5.8, 9.0, "the tray pushes what's before it")
	_past(200, "Rider", "x", 4.5, 6.5, "it rides the cart's deck")
	_past(200, "Prize", "y", 2.0, 1000.0, "the walker's reach threw it")
	_near(28, "OnShelf", Vector3(1, 1, -20), 0.1, "it stands on the shelf")
	_past(100, "OnShelf", "y", -1000.0, -1.0, "the shelf went with the node it was under")
	_near(200, "Rail/Riser", Vector3(6.65, 3.33, -40), 0.1, "it rises by itself as it's taken along")
	_near(200, "OnRiser", Vector3(6.65, 4.33, -40), 0.6, "a crate on it goes along")
	_turned(200, "Rail/Riser", 1.667)


func _flat() -> void:
	_near(28, "OnDoor", Vector2(200, -50), 3.0, "it stands on the door")
	_past(100, "OnDoor", "y", 50.0, 100000.0, "the door turned away from under it")
	_near(100, "OverDoor", Vector2(0, 150), 3.0, "it landed where the door is")
	_near(40, "Pivot/Arm/Door", Vector2(0, 200), 0.1, "a wall under a plain node under what turns")
	_near(100, "OnApart", Vector2(-400, -50), 3.0, "Top Level, so it doesn't turn")
	_near(100, "OverGround", Vector2(-315, -57), 3.0, "it landed on the tile that turned")
	_near(28, "OnBlock", Vector2(2000, -37.5), 3.0, "it stands on the block")
	_near(100, "OnBlock", Vector2(2000, -50), 3.0, "the block grew under it")
	_near(120, "OverOther", Vector2(2400, -50), 3.0, "the block's second shape grew and went out")
	_near(120, "OverLift", Vector2(1700, -75), 3.0, "a platform under what grows")
	_near(60, "Grower/Block", Vector2(2, 1), 0.01, "as it's shown", true)
	_near(60, "Grower/Lift", Vector2(2, 2), 0.01, "as it's shown", true)
	_near(60, "Grower/Lift", Vector2(1700, 0), 0.1, "as it's shown")
	_near(40, "Wall", Vector2(4200, 0), 0.1, "a wall code moves, as it's shown")
	_near(100, "OverWall", Vector2(4200, -50), 3.0, "it landed on the wall")
	_near(40, "Slab/Holder/Side", Vector2(5350, 0), 0.1, "a wall under a platform code moves")
	_near(100, "OverSide", Vector2(5350, -50), 3.0, "it landed on that wall")
	_past(200, "Cart", "x", 255.0, 275.0, "the cart drives")
	_past(200, "Cart/Tray", "x", 255.0, 275.0, "its tray with it")
	_past(200, "Pushed", "x", 300.0, 500.0, "the tray pushes what's before it")
	_past(200, "Rider", "x", 200.0, 350.0, "it rides the cart's deck")
	_past(200, "Prize", "y", 5300.0, 100000.0, "the walker's reach threw it")
	_near(28, "OnShelf", Vector2(-1950, -50), 3.0, "it stands on the shelf")
	_past(100, "OnShelf", "y", 50.0, 100000.0, "the shelf went with the node it was under")
	_near(200, "Rail/Riser", Vector2(-5667, -166.7), 4.0, "it rises by itself as it's taken along")
	_turned(200, "Rail/Riser", 1.667)


func _process(_delta: float) -> bool:
	var scene := current_scene
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if scene != null and tick != last:
		for c: Array in checks:
			if c[0] > last and c[0] <= tick and not c[2].call(scene):
				failures.append("tick %d, wanted %s: was %s" % [tick, c[1], c[3].call(scene)])
		last = tick
	if tick > most or (runner and runner.error != "") or Time.get_ticks_msec() > 60000:
		if tick <= most:
			failures.append("the rig's match didn't run to tick %d: %s" % [most, runner.error if runner else "no Purr autoload"])
		for f in failures:
			printerr("FAIL ", f)
		if tick > most:
			print("%d of %d checks of carried bodies hold" % [checks.size() - failures.size(), checks.size()])
		quit(0 if failures.is_empty() else 1)
	return false
