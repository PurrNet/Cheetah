## Plays the rig of collision shapes (rig.tscn or rig2d.tscn, the main scene of purr_godot_shapes's copy of the demo, its
## scripts GDScript's or C#'s) and looks at chosen ticks: what stood on a shape falls through it once it's off, a character
## goes on by the shape that's on, a mask set from code stops it, and each CollisionShape node shows `disabled` as the
## match has it.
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
	Session.start()


func _y(tick: int, path: String, low: float, high: float, why: String) -> void:
	_at(tick, path, "y", low, high, why)


func _x(tick: int, path: String, low: float, high: float, why: String) -> void:
	_at(tick, path, "x", low, high, why)


func _at(tick: int, path: String, axis: String, low: float, high: float, why: String) -> void:
	checks.append([tick, "%s: %s's %s between %s and %s" % [why, path, axis, low, high],
		func(scene: Node) -> bool: return scene.get_node(path).global_position[axis] > low and scene.get_node(path).global_position[axis] < high,
		func(scene: Node) -> String: return str(scene.get_node(path).global_position)])


func _off(tick: int, path: String, off: bool) -> void:
	checks.append([tick, "%s %s" % [path, "disabled" if off else "on"], func(scene: Node) -> bool: return scene.get_node(path).disabled == off,
		func(scene: Node) -> String: return str(scene.get_node(path).disabled)])


func _deep() -> void:
	_y(28, "Ball", 4.6, 4.9, "it stands on the deck")
	_off(28, "Bridge/Deck", false)
	_off(60, "Bridge/Deck", true)
	_y(85, "Ball", -1.0, 1.0, "it fell through the deck")
	_off(100, "Bridge/Deck", false)
	checks.append([165, "a crate made over the shut deck on its leg: y about 5.75", func(scene: Node) -> bool: return absf(_made(scene).position.y - 5.75) < 0.1,
		func(scene: Node) -> String: return str(_made(scene).position)])
	checks.append([230, "the crate down by its leg's length: y about 4.75, its Leg disabled", func(scene: Node) -> bool: return absf(_made(scene).position.y - 4.75) < 0.1 and _made(scene).get_node("Leg").disabled,
		func(scene: Node) -> String: return str(_made(scene).position)])
	_x(58, "Hero", -1.6, -0.5, "standing, it can't walk under the beam")
	_off(80, "Hero/Standing", true)
	_off(80, "Hero/Crouched", false)
	_x(150, "Hero", 1.0, 5.0, "crouched, it can")
	_y(150, "Hero", 0.8, 1.05, "crouched, it's on the floor by the shape it has now")
	_x(58, "Ghost", -1.0, -0.6, "a wall stops it")
	_x(110, "Ghost", 1.2, 3.0, "with its shape off it goes through")
	_x(330, "Ghost", 11.0, 11.5, "with it on again the next wall stops it")
	_x(200, "Sentry", 1.0, 1.5, "the wall its mask leaves out it went through, and the one it has since stops it")
	_y(55, "LeftBall", 4.6, 4.9, "on the shelf")
	_y(55, "RightBall", 4.6, 4.9, "on the shelf")
	_y(130, "LeftBall", -1.0, 1.0, "the shelf left its layers")
	_y(130, "RightBall", -1.0, 1.0, "...and so did its second shape")
	_x(58, "Ducker", -1.6, -0.5, "as tall as it starts, it can't walk under the beam")
	_x(150, "Ducker", 1.0, 5.0, "half as tall, it can")
	_y(150, "Ducker", 0.8, 1.05, "half as tall, it's on the floor by its shape")
	_has(58, "Ducker/Shape", "height", 1.8)
	_has(80, "Ducker/Shape", "height", 0.9)
	_has(80, "Ducker/Shape", "position", Vector3(0, -0.45, 0))
	_y(58, "RimBall", 4.6, 4.9, "it stands on the plate's rim")
	_y(130, "RimBall", -1.0, 1.0, "the plate shrank from under it")
	_y(130, "MidBall", 4.6, 4.9, "...and not from under the one at its middle")
	_has(80, "Shrinker/Shape", "size", Vector3(1, 0.5, 1))
	checks.append([80, "simulated code reads the plate 1 wide", func(scene: Node) -> bool: return scene.get_node("Shrinker").get("wide" if "wide" in scene.get_node("Shrinker") else "Wide") == 1.0,
		func(scene: Node) -> String: return str(scene.get_node("Shrinker").get("wide"))])
	_y(130, "TwinBall", -1.0, 1.0, "the plates have one Shape")
	_y(130, "StepBall", 2.4, 2.6, "the step is twice as tall under a node twice as large")


func _flat() -> void:
	_y(28, "Ball", 285.0, 295.0, "it stands in the hull")
	_y(110, "Ball", 400.0, 420.0, "every piece of the polygon went off, so it lies on the beam under it")
	_off(60, "Bridge/Hull", true)
	_x(58, "Hero", -80.0, -20.0, "standing, it can't walk under the beam")
	_x(150, "Hero", 50.0, 400.0, "crouched, it can")
	_off(150, "Hero/Standing", true)
	_off(150, "Hero/Crouched", false)
	_x(58, "Ghost", 760.0, 795.0, "a wall stops it")
	_x(110, "Ghost", 800.0, 1000.0, "with its shape off it goes through")
	_x(58, "Ducker", -1080.0, -1020.0, "as tall as it starts, it can't walk under the beam")
	_x(150, "Ducker", -950.0, -600.0, "a third as tall, it can")
	_has(80, "Ducker/Shape", "size", Vector2(20, 20))
	_has(80, "Ducker/Shape", "position", Vector2(0, 20))
	_y(20, "PlateBall", 170.0, 190.0, "it stands on the tilted plate")
	_y(150, "PlateBall", 400.0, 500.0, "the plate shrank from under it")
	_has(80, "Shrinker/Pill", "height", 80.0)
	_y(58, "Stone", 155.0, 165.0, "it lies on the round pill")
	_y(200, "Stone", 135.0, 145.0, "the pill grew under it")
	_y(58, "HullBall", 185.0, 195.0, "it stands in the hull")
	_y(150, "HullBall", 235.0, 245.0, "the hull went down, and it with it")


# A collision shape's place, or its Shape's size, as this machine's node shows it
func _has(tick: int, path: String, name: String, value: Variant) -> void:
	var held := func(scene: Node) -> Variant: return scene.get_node(path).position if name == "position" else scene.get_node(path).shape.get(name)
	checks.append([tick, "%s's %s %s" % [path, name, value], func(scene: Node) -> bool: return is_equal_approx(held.call(scene), value) if value is float else held.call(scene).is_equal_approx(value),
		func(scene: Node) -> String: return str(held.call(scene))])


# What code made of crate.tscn
func _made(scene: Node) -> Node3D:
	for n in scene.get_children():
		if n.has_node("Leg"):
			return n
	return Node3D.new()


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
			print("%d of %d checks of switched shapes hold" % [checks.size() - failures.size(), checks.size()])
		quit(0 if failures.is_empty() else 1)
	return false
