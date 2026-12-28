## What `Purr.set_input` does with an input's fields that add up between two ticks (`Simulated.accumulate`), with no game: each
## goes to the game once and is 0 in the object set and in what the runner keeps, whatever else the input holds stays, and what
## moved while the game was still starting goes to none of its ticks.
extends SceneTree

# The input, made here so that no build of the project has it
const AIM := ["class_name Aim", "extends SimulatedInput", "var yaw := 0.0", "var look := Vector2.ZERO", "var steps := 0", "var pushed := Vector3i.ZERO", "var tapped := false",
	"func _init() -> void:", "	Simulated.accumulate(look)", "	Simulated.accumulate(steps)", "	Simulated.accumulate(pushed)", "	Simulated.accumulate(tapped)",
	"func move(by: int) -> void:", "	look.x += 0.5 * by", "	steps += by", "	pushed.y -= by", "	tapped = true"]
const SCHEMA := {"types": [{"name": "Aim", "kind": "input", "fields": [
	{"name": "yaw"}, {"name": "look", "accumulate": true}, {"name": "steps", "accumulate": true}, {"name": "pushed", "accumulate": true}, {"name": "tapped", "accumulate": true}]}], "inputs": [0]}


class TestRunner extends PurrRunner:
	func _ready() -> void:
		pass # The test says when there's a game


class Game extends Object:
	var running := false
	var says := 0
	var had := []   # Each one it was given

	func is_running() -> bool:
		return running

	func set_input(input_name: String, fields: Dictionary) -> int:
		if says == 0:
			had.append([input_name, fields.duplicate()])
		return says

	func last_error() -> String:
		return "Purr: refused"

	func close() -> void:
		pass


var failed := 0


func _check(ok: bool, what: String) -> void:
	if not ok:
		failed += 1
		printerr("FAIL: " + what)


func _initialize() -> void:
	var runner := TestRunner.new()
	var script := GDScript.new()
	script.source_code = "\n".join(AIM)
	_check(script.reload() == OK, "the test's input reads")
	var aim = script.new()
	var game := Game.new()
	# No game yet, then one that's starting, then one that isn't ready: each frame moves a little
	for i in 6:
		if i == 2:
			runner.simulation = game
		if i == 4:
			game.running = true
			game.says = 1
			runner.schema = PurrSchema.parse(JSON.stringify(SCHEMA))
		aim.yaw = i
		aim.move(1)
		_check(runner.set_input(aim), "an input set before the game is there is kept")
	_check(game.had.is_empty(), "a game that isn't there was given nothing")
	game.says = 0
	for waiting in runner._inputs_wait.keys():
		runner._give_input(waiting)
	_check(game.had == [["Aim", {"yaw": 5.0, "look": Vector2.ZERO, "steps": 0, "pushed": Vector3i.ZERO, "tapped": false}]], "what moved before the game is in none of its ticks: %s" % [game.had])
	_check(aim.look == Vector2.ZERO and aim.steps == 0 and aim.pushed == Vector3i.ZERO and not aim.tapped and aim.yaw == 5.0, "and the object starts from none")
	game.had.clear()

	# Each frame's, once
	for i in 3:
		aim.move(i + 1)
		aim.move(1)
		_check(runner.set_input(aim), "an input of the game's is set")
		_check(aim.look == Vector2.ZERO and aim.steps == 0 and aim.pushed == Vector3i.ZERO and not aim.tapped and aim.yaw == 5.0, "a field that adds up is 0 in the object once it's set, and the others stay")
	_check(runner.set_input(aim), "set again with nothing moved")
	_check(game.had.map(func(one): return one[1].steps) == [2, 3, 4, 0] and game.had.map(func(one): return one[1].look.x) == [1.0, 1.5, 2.0, 0.0],
		"the game had each frame's movement once: %s" % [game.had])
	_check(game.had.map(func(one): return one[1].tapped) == [true, true, true, false], "a bool too: %s" % [game.had])
	_check(typeof(game.had[0][1].steps) == TYPE_INT and typeof(game.had[3][1].pushed) == TYPE_VECTOR3I, "in the fields' own types")

	# No number moved nothing, and stays in no field
	aim.look = Vector2(NAN, INF)
	_check(runner.set_input(aim) and aim.look == Vector2.ZERO, "a field that was no number is 0 after it")

	# One the game refuses keeps what it has
	aim.move(2)
	game.says = 2
	print("(an error said here is the test's)")
	_check(not runner.set_input(aim) and aim.steps == 2, "an input the game refused is as it was")

	# C#'s, whose struct is its own copy: the runner keeps none of it
	game.says = 0
	game.had.clear()
	_check(runner.input_raw("Aim", {"yaw": 1.0, "look": Vector2(3, 0), "steps": 4}), "C#'s input is set")
	_check(game.had == [["Aim", {"yaw": 1.0, "look": Vector2(3, 0), "steps": 4}]], "with what moved: %s" % [game.had])
	_check(runner._given_inputs["Aim"] == {"yaw": 1.0, "look": Vector2.ZERO, "steps": 0}, "which the runner keeps none of: %s" % [runner._given_inputs])
	runner.free()
	if failed == 0:
		print("ok: what adds up in an input goes to the game once")
	quit(1 if failed else 0)
