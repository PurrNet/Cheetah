## Plays the 2D playground (godot/Demo2D, purr_godot_demo2d's copy) alone to tick 420 and checks what a person would
## see: the first player's CharacterBody2D lands on the floating tiles by move_and_slide, then runs right (D held from
## tick 120 to 270) off them onto the floor of the TileMapLayer and through the zone; the crate rests on the floor in
## the zone; the Area2D's body_entered and body_exited counted it and the player; the bob on its PinJoint2D swings past
## under its pin and keeps its length; the platform on the DampedSpringJoint2D hangs and bounces below its hook.
extends SceneTree

const Kit := preload("res://tests/test_kit.gd")
const TICKS := 420
const PIN := Vector2(880, 260)
const HOOK := Vector2(240, 220)
var last := -1
var pressed := false
var released := false
var player_at := {}     # tick: Vector2
var bob_at := {}
var weight_at := {}
var crate_at := {}


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var scene := current_scene
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if scene != null and tick != last and tick > 0:
		last = tick
		var bodies := Simulated.find_all(Player)
		if bodies.size() == 1:
			player_at[tick] = (bodies[0] as Node2D).global_position
		bob_at[tick] = (scene.get_node("Bob") as Node2D).global_position
		weight_at[tick] = (scene.get_node("Weight") as Node2D).global_position
		crate_at[tick] = (scene.get_node("Crate") as Node2D).global_position
		if tick >= 120 and not pressed:
			pressed = true
			Kit.press(KEY_D, true)
		if tick >= 270 and not released:
			released = true
			Kit.press(KEY_D, false)
	if scene == null or (runner and runner.error == "" and tick < TICKS and Time.get_ticks_msec() < 60000):
		return false
	var failures := PackedStringArray()
	if runner == null or runner.error != "" or tick < TICKS:
		failures.append("the playground's match didn't run to tick %d: %s" % [TICKS, runner.error if runner else "no Purr autoload"])
		return _end(failures)
	var players := Simulated.find_all(Player)
	if players.size() != 1 or not (players[0] as Player).is_owner:
		failures.append("one body, this machine's player's, and there are %d" % players.size())
		return _end(failures)
	for b in ["Crate", "Bob", "Weight"]:
		if not (scene.get_node(b) as RigidBody2D).freeze:
			failures.append("%s (a RigidBody2D) isn't frozen: the match doesn't have it, and Godot's own physics moves it" % b)
	# Godot's own condition for the warning beside a node in the Scene dock
	for body: CollisionObject2D in scene.find_children("*", "CollisionObject2D", true, false):
		if body.get_shape_owners().is_empty():
			failures.append("%s (%s) has no collision shape, which the editor warns of" % [body.name, body.get_class()])
	# The player: on the floating tiles (their top at y 320, the body 48 tall) before D, on the floor (top 512) after
	var on_tiles := _at(player_at, 110)
	_near(failures, "the body stands on the floating tiles, y", on_tiles.y, 296.0, 2.0)
	_near(failures, "...where it started, x", on_tiles.x, 416.0, 1.0)
	var ran := _at(player_at, TICKS)
	if ran.x < 900.0:
		failures.append("D held for 150 ticks ran the body right from x 416 past the zone (to x 900 and more), and it's at x %.1f" % ran.x)
	_near(failures, "the body stands on the TileMapLayer's floor after running, y", ran.y, 488.0, 2.0)
	# The crate: dropped into the zone, resting on the floor; pushed right along it by the body
	_near(failures, "the crate rests on the floor, y (tick 110)", _at(crate_at, 110).y, 488.0, 1.5)
	var zone := scene.get_node("Zone") as Zone
	if zone.entered < 2 or zone.exited < 1:
		failures.append("the crate fell into the zone and the body ran through it: body_entered should have come at least twice and body_exited at least once, and came %d and %d times" % [zone.entered, zone.exited])
	if zone.inside != zone.entered - zone.exited:
		failures.append("the zone's count of what's in it (%d) isn't what came (%d) less what left (%d)" % [zone.inside, zone.entered, zone.exited])
	# The bob: it starts 180 left of its pin, swings under it and past to the right, and stays 180 from it
	var right := -1e9
	var longest := 0.0
	var shortest := 1e9
	for t in bob_at:
		right = maxf(right, bob_at[t].x)
		var d: float = (bob_at[t] as Vector2).distance_to(PIN)
		longest = maxf(longest, d)
		shortest = minf(shortest, d)
	if right < PIN.x + 60.0:
		failures.append("the bob on the PinJoint2D swung no farther right than x %.1f, and swings past under its pin (x %.0f) to the other side" % [right, PIN.x])
	if longest > 183.0 or shortest < 177.0:
		failures.append("the PinJoint2D holds the bob 180 from its pin, and it was from %.1f to %.1f away" % [shortest, longest])
	# The spring's platform: below its hook, by its rest length and what its weight stretches it (about 49)
	var low := -1e9
	var high := 1e9
	for t in range(300, TICKS):
		var w := _at(weight_at, t)
		low = maxf(low, w.y)
		high = minf(high, w.y)
	if high < 400.0 or low > 520.0:
		failures.append("the DampedSpringJoint2D's platform hangs from %.1f to %.1f in ticks 300 to %d, and should be within 400 to 520 (its hook at 220, rest length 200)" % [high, low, TICKS])
	print("the playground: body on the tiles at %s, ran to %s; crate at rest at %s; zone %d in, %d out; bob %.1f to %.1f from its pin, right to x %.1f; spring's platform from y %.1f to %.1f" % [
		on_tiles, ran, _at(crate_at, 110), zone.entered, zone.exited, shortest, longest, right, high, low])
	return _end(failures)


func _at(record: Dictionary, t: int) -> Vector2:
	while t > 0 and not record.has(t):
		t -= 1
	return record.get(t, Vector2.ZERO)


func _near(failures: PackedStringArray, what: String, got: float, want: float, within: float) -> void:
	if absf(got - want) > within:
		failures.append("%s: %.2f, and it should be %.2f within %.2f" % [what, got, want, within])


func _end(failures: PackedStringArray) -> bool:
	if failures.is_empty():
		print("ok: the 2D playground plays as a person would see it")
		quit(0)
	else:
		for f in failures:
			printerr("FAIL " + f)
		quit(1)
	return true
