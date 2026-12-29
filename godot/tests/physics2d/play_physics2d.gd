## Plays the 2D rig (rig2d.tscn, the main scene of purr_godot_physics2d's copy of the demo) in the match to tick 360,
## checks what it made of Godot's 2D physics nodes, and holds each body's run against Godot's own 2D physics running
## the same scene (twin2d.gd, whose file is given): where each comes to rest on a floor and on a TileMapLayer, a crate
## in flight, a bob on a PinJoint2D swinging, a GrooveJoint2D's end, a DampedSpringJoint2D's rest and a character run
## by move_and_slide. Prints the table of both and the tolerance each is held to.
extends SceneTree

const BODIES := ["Deck", "Cargo", "Crate", "Ball", "TileBox", "Bob", "Slider", "Weight", "Hero", "Drop", "Riser", "Jumper", "Cart", "Lift", "Rider", "LiftRider", "Bouncer", "Drifter", "PressLeft", "PressRight", "PressBall", "Climber", "Pushed", "Pusher", "Ducker", "Press", "Slipper", "Faller"]
const TICKS := 360
var twin := {}
var record := {}   # name: {tick: Vector2}
var last := -1


func _initialize() -> void:
	twin = JSON.parse_string(FileAccess.get_file_as_string(OS.get_cmdline_user_args()[0]))
	for b in BODIES:
		record[b] = {}
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var scene := current_scene
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if scene != null and tick != last and tick > 0:
		last = tick
		for b in BODIES:
			record[b][tick] = (scene.get_node(b) as Node2D).global_position
	if scene == null or (runner and runner.error == "" and tick < TICKS and Time.get_ticks_msec() < 60000):
		return false
	var failures := PackedStringArray()
	if runner == null or runner.error != "" or tick < TICKS:
		failures.append("the rig's match didn't run to tick %d: %s" % [TICKS, runner.error if runner else "no Purr autoload"])
		return _end(failures)
	# The match moves the rig's bodies, not Godot: the runner freezes each RigidBody2D it shows (else Godot's own
	# physics would move them and the rows below would hold Godot against itself)
	for b in ["Cargo", "Crate", "Ball", "TileBox", "Bob", "Slider", "Weight", "Drop", "Riser"]:
		if not (scene.get_node(b) as RigidBody2D).freeze:
			failures.append("%s (a RigidBody2D) isn't frozen: the match doesn't have it, and Godot's own physics moves it" % b)
	# A pixel per tick. Allow the initial slip while friction accelerates the crate.
	var cargo := _at("Cargo", 140)
	var deck := _at("Deck", 140)
	if cargo.x < -1870.0 or absf(cargo.x - deck.x) > 8.0 or absf(deck.y - cargo.y - 37.0) > 2.0:
		failures.append("the moving deck at %s should carry its rigid cargo, found at %s" % [deck, cargo])
	_parity(failures)
	var rider := scene.get_node("LiftRider")
	if rider.grounded_ticks != 90 or rider.rising_ticks != 90:
		failures.append("during 90 ticks on the rising lift, the rider was grounded for %d and saw platform velocity -60 px/s for %d" % [rider.grounded_ticks, rider.rising_ticks])
	# The match alone: an Area2D's signals, the probe's rays and shape queries
	var zone := scene.get_node("Zone")
	if zone.entered < 1 or zone.exited < 1:
		failures.append("the crate fell through the Zone (an Area2D): body_entered and body_exited should each have come, and came %d and %d times" % [zone.entered, zone.exited])
	var drifter := scene.get_node("Drifter")
	if drifter.walls < 60 or drifter.floors > 0:
		failures.append("a floating character meets walls alone, whichever way they face: it was on a wall in %d ticks, on a floor or a ceiling in %d" % [drifter.walls, drifter.floors])
	var probe := scene.get_node("Probe")
	_near(failures, "a ray down at the crate meets its top", probe.crate_top, -84.0, 1.0)
	_near(failures, "...facing up", probe.up, 1.0, 0.01)
	_near(failures, "a ray down at the TileMapLayer's platform meets its top", probe.tile_top, -264.0, 1.0)
	if probe.blind:
		failures.append("a ray with a mask of layer 2 (which no body is on) met something")
	# A 20 pixel square from y -500 down 1000 meets the floor's top (y -20) when its middle is at -30: 0.47 of the way,
	# less Box2D's slop (half a pixel)
	_near(failures, "a RectangleShape2D cast down onto the floor goes this much of the way", probe.dropped, 0.47, 0.002)
	if probe.crowd != 2:
		failures.append("a circle of radius 60 around the resting crate should overlap the crate and the floor (2 bodies, not the Zone, an area), and overlapped %d" % probe.crowd)
	# What every input carries of the canvas, in the game's pixels
	var camera := scene.get_node("Camera") as Camera2D
	var size := root.get_visible_rect().size
	var up := Vector2.UP.rotated(camera.rotation)
	if not probe.flat:
		failures.append("a 2D match's PlayerCamera is orthographic, and it says it isn't")
	_near(failures, "the player's camera is where the Camera2D is, x", probe.eye.x, camera.position.x, 0.02)
	_near(failures, "...and y", probe.eye.y, camera.position.y, 0.02)
	_near(failures, "...its up is the screen's, x", probe.above.x, up.x, 0.0001)
	_near(failures, "...and y", probe.above.y, up.y, 0.0001)
	_near(failures, "...as tall as what the screen shows", probe.tall, size.y / camera.zoom.y, 0.2)
	_near(failures, "...in the screen's shape", probe.shape, size.x / size.y, 0.001)
	return _end(failures)


# The match's run against Godot's, aligned on the crate's free fall (the step Godot's first frame records may be the
# match's first or second)
func _parity(failures: PackedStringArray) -> void:
	for t in range(1, TICKS + 1):
		if not record["Crate"].has(t):
			failures.append("missing physics sample at tick %d" % t)
			return
	var best := 0
	var best_error := INF
	for shift in range(-2, 3):
		var e := 0.0
		for t in range(5, 25):
			e += absf(_at("Crate", t).y - _twin("Crate", t + shift).y)
		if e < best_error:
			best_error = e
			best = shift
	var rows := []
	# What each is held to, and why: Box2D keeps bodies apart by its slop (half a pixel at 100 pixels a meter) where
	# Godot keeps them by its contact margin; a free fall differs by Box2D's 4 substeps; a swing by the two solvers' joint
	rows.append(_row(failures, "crate at rest on the floor, y (tick 300)", _at("Crate", 300).y, _twin("Crate", 300 + best).y, 1.5))
	rows.append(_row(failures, "ball at rest on the floor, y (tick 300)", _at("Ball", 300).y, _twin("Ball", 300 + best).y, 1.5))
	rows.append(_row(failures, "box at rest on the TileMapLayer, y (tick 300)", _at("TileBox", 300).y, _twin("TileBox", 300 + best).y, 1.5))
	# Pressed against a wall of tiles as they fall, one missing behind its face: they slide down it, in free fall
	rows.append(_row(failures, "box down a wall of tiles with a hole behind, y (tick 85)", _at("Slipper", 85).y, _twin("Slipper", 85 + best).y, 24.0))
	rows.append(_row(failures, "...held by its face, x (tick 85)", _at("Slipper", 85).x, _twin("Slipper", 85 + best).x, 1.5))
	rows.append(_row(failures, "character down it, y (tick 80, a tick is 22 pixels there)", _at("Faller", 80).y, _twin("Faller", 80).y, 24.0))
	rows.append(_row(failures, "...held by its face, x (tick 80)", _at("Faller", 80).x, _twin("Faller", 80).x, 1.5))
	rows.append(_row(failures, "crate in free fall, y (tick 15)", _at("Crate", 15).y, _twin("Crate", 15 + best).y, 2.0))
	rows.append(_row(failures, "groove's slider at its end, y (tick 300)", _at("Slider", 300).y, _twin("Slider", 300 + best).y, 1.5))
	rows.append(_row(failures, "spring's weight, mean y over ticks 300-360", _mean("Weight", 300, TICKS, 0), _mean("Weight", 300, TICKS, best, true), 2.0))
	# The bob: when it first passes under the pin, and how far it swings past it
	var cross := [_crossing(func(t): return _at("Bob", t)), _crossing(func(t): return _twin("Bob", t + best))]
	rows.append(_row(failures, "bob passes under the pin, tick", cross[0], cross[1], 2.0))
	var far := [_farthest(func(t): return _at("Bob", t)), _farthest(func(t): return _twin("Bob", t + best))]
	rows.append(_row(failures, "bob's first swing past the pin, x", far[0], far[1], 4.0))
	rows.append(_row(failures, "bob's distance from the pin (tick 120)", _at("Bob", 120).distance_to(Vector2(0, -500)), _twin("Bob", 120 + best).distance_to(Vector2(0, -500)), 1.0))
	# The character: its own ticks, which both count alike
	rows.append(_row(failures, "character after running 60 ticks, x (tick 90)", _at("Hero", 90).x, _twin("Hero", 90).x, 2.0))
	rows.append(_row(failures, "character standing on the floor, y (tick 300)", _at("Hero", 300).y, _twin("Hero", 300).y, 1.5))
	# One-way platforms: solid from above, passed through from below and from the side
	rows.append(_row(failures, "ball dropped on a one-way shelf, y (tick 300)", _at("Drop", 300).y, _twin("Drop", 300 + best).y, 1.5))
	rows.append(_row(failures, "ball thrown up through the shelf, highest y", _highest(func(t): return _at("Riser", t)), _highest(func(t): return _twin("Riser", t)), 4.0))
	rows.append(_row(failures, "...and at rest on it, y (tick 300)", _at("Riser", 300).y, _twin("Riser", 300 + best).y, 1.5))
	rows.append(_row(failures, "character through a one-way gate's side, x (tick 85)", _at("Jumper", 85).x, _twin("Jumper", 85).x, 2.0))
	rows.append(_row(failures, "character jumping up through a ledge, highest y", _highest(func(t): return _at("Jumper", t)), _highest(func(t): return _twin("Jumper", t)), 4.0))
	rows.append(_row(failures, "...and standing on it, y (tick 300)", _at("Jumper", 300).y, _twin("Jumper", 300).y, 1.5))
	# What moves under a character takes it along: a tick of the cart's is a pixel, which Godot's is behind by
	rows.append(_row(failures, "character on a cart, x (tick 140)", _at("Rider", 140).x, _twin("Rider", 140).x, 3.0))
	rows.append(_row(failures, "...jumping on it, highest y", _highest(func(t): return _at("Rider", t) if t > 60 else Vector2.ZERO), _highest(func(t): return _twin("Rider", t) if t > 60 else Vector2.ZERO), 4.0))
	rows.append(_row(failures, "...in the air, x (tick 170)", _at("Rider", 170).x, _twin("Rider", 170).x, 3.0))
	rows.append(_row(failures, "character going up on a lift, y (tick 140)", _at("LiftRider", 140).y, _twin("LiftRider", 140).y, 3.0))
	rows.append(_row(failures, "...and down, y (tick 300)", _at("LiftRider", 300).y, _twin("LiftRider", 300).y, 3.0))
	_near(failures, "a character on a cart stays where it stands on it", _at("Rider", 140).x - _at("Cart", 140).x, _at("Rider", 60).x - _at("Cart", 60).x, 0.1)
	_near(failures, "...and so it does after it jumped", _at("Rider", 340).x - _at("Cart", 340).x, _at("Rider", 260).x - _at("Cart", 260).x, 0.1)
	_near(failures, "a character on a lift going up stays on it", _at("LiftRider", 140).y - _at("Lift", 140).y, -25.5, 1.0)
	_near(failures, "...and on one going down", _at("LiftRider", 300).y - _at("Lift", 300).y, -25.5, 1.0)
	# move_and_collide between two walls: turned back by the first, and by the second. A tick is 4 pixels, which what is
	# shown may be behind by, and it keeps a pixel from a wall; one that never turned would be 100 pixels off
	rows.append(_row(failures, "character bounced by move_and_collide, x (tick 25)", _at("Bouncer", 25).x, _twin("Bouncer", 25).x, 5.0))
	rows.append(_row(failures, "...and by the other wall, x (tick 45)", _at("Bouncer", 45).x, _twin("Bouncer", 45).x, 5.0))
	# Floating motion mode: along a slanted wall, into a corner, still against a wall met squarely, and away
	for t: int in [40, 75, 120, 155, 200, 235, 280, 340]:
		rows.append(_row(failures, "floating character, x (tick %d)" % t, _at("Drifter", t).x, _twin("Drifter", t).x, 5.0))
		rows.append(_row(failures, "...and y", _at("Drifter", t).y, _twin("Drifter", t).y, 5.0))
	# In something, a character goes out of it the shortest way, never up and up
	for b: Array in [["two characters pressed together, the left one", "PressLeft"], ["...and the right one", "PressRight"],
			["character on a ball, pressed against a wall", "Climber"], ["character a cart pushes", "Pushed"], ["character a press comes down on", "Ducker"]]:
		for t: int in [120, 300]:
			rows.append(_row(failures, "%s, x (tick %d)" % [b[0], t], _at(b[1], t).x, _twin(b[1], t).x, 2.0))
			rows.append(_row(failures, "...and y", _at(b[1], t).y, _twin(b[1], t).y, 2.0))
	print("parity with Godot's own 2D physics (the twin's steps aligned by %+d):" % best)
	print("| what | match | Godot | difference | held to |")
	print("|---|---|---|---|---|")
	for r in rows:
		print(r)


func _at(b: String, t: int) -> Vector2:
	return record[b][t]


func _twin(b: String, t: int) -> Vector2:
	var list: Array = twin[b]
	var p: Array = list[clampi(t - 1, 0, list.size() - 1)]
	return Vector2(p[0], p[1])


func _mean(b: String, from: int, to: int, shift: int, of_twin := false) -> float:
	var s := 0.0
	for t in range(from, to):
		s += (_twin(b, t + shift) if of_twin else _at(b, t)).y
	return s / (to - from)


func _crossing(at: Callable) -> float:
	for t in range(2, 120):
		if (at.call(t) as Vector2).x <= 0.0:
			return t
	return -1


func _farthest(at: Callable) -> float:
	var least := 1e9
	for t in range(2, 120):
		least = minf(least, (at.call(t) as Vector2).x)
	return least


func _highest(at: Callable) -> float:
	var least := 1e9
	for t in range(2, 200):
		least = minf(least, (at.call(t) as Vector2).y)
	return least


func _row(failures: PackedStringArray, what: String, mine: float, godot: float, within: float) -> String:
	var d := mine - godot
	if absf(d) > within:
		failures.append("%s: the match has %.2f and Godot %.2f, %.2f apart, past %.2f" % [what, mine, godot, d, within])
	return "| %s | %.2f | %.2f | %+.2f | %.2f |" % [what, mine, godot, d, within]


func _near(failures: PackedStringArray, what: String, got: float, want: float, within: float) -> void:
	if absf(got - want) > within:
		failures.append("%s at %.3f, and it was %.3f" % [what, want, got])


func _end(failures: PackedStringArray) -> bool:
	var ok := failures.is_empty()
	var rec := {"scenario": "C09_physics_2d", "frontend": "godot", "pass": ok, "ticks": TICKS}
	if not ok:
		rec["reason"] = failures[0]
	print("PURR_CONFORMANCE " + JSON.stringify(rec))
	if ok:
		print("ok: the 2D rig's match ran to tick %d, as Godot's own physics within the tolerances above" % TICKS)
		quit(0)
	else:
		for f in failures:
			printerr("FAIL " + f)
		quit(1)
	return true
