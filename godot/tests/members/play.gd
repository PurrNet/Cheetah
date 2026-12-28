## Measures what the runner's frame costs by how many nodes it shows: a crowd of members coming in
## one tick, standing, walking, one in a hundred walking, one coming and one going a tick, a one-line view on each, a
## list held by each, a thousand sending an event a tick, or changing a field, that each hears; and what a worker's list
## costs the frame it comes in. Beside each, the same nodes made or moved by a loop with no framework. Median and p95,
## printed.
## Nothing is held to a number, since a number is this machine's; what is held is the result: every node where the
## match has it, and every event heard once.
##   godot --headless --path <project> --script res://tests/members/play.gd -- [members|viewers|keepers|events|lists] [count] [frames]
## The figures are the binary's that runs it: the editor's, or an export template's.
extends SceneTree

## Says when Godot's nodes began and ended their own `_process` this frame
class Mark extends Node:
	var at := 0

	func _process(_delta: float) -> void:
		at = Time.get_ticks_usec()


const DT := 1.0 / 60.0
const SHORT := 1.0 / 960.0   # a frame no tick is due in, fifteen of sixteen

var what := "members"
var count := 10000
var frames := 240
var runner: PurrRunner
var crowd: Node
var csharp := false
var hand: Node            # the C# half of the hand-written loops (Hand.cs)
var hand_gd: RefCounted   # the reads of GDScript's crowd (hand.gd)
var plain: Array[Node3D] = []
var places := PackedVector3Array()
var steps: Array = []     # what is left to do, each called once a frame until it returns true
var samples := {}
var waited := 0
var failed := false
var first := Mark.new()
var last := Mark.new()


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() > 0:
		what = args[0]
	if args.size() > 1:
		count = int(args[1])
	if args.size() > 2:
		frames = int(args[2])
	first.process_priority = -1000
	last.process_priority = 1000
	root.add_child.call_deferred(first)
	root.add_child.call_deferred(last)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	if failed:
		quit(1)
		return true
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		return _fail("the match stopped: " + runner.error)
	if crowd == null:
		if runner.packet == null or runner.packet.tick < 10 or runner._by_entity.is_empty():
			return false
		crowd = current_scene.get_node("Crowd")
		csharp = crowd.has_method(&"_PurrSetEntity")
		if csharp:
			hand = load("res://tests/members/Hand.cs").new()
		runner.set_process(false)   # each frame below runs it once, so that a frame of Godot's is a frame of the match's
		_plan()
	if steps.is_empty():
		if hand != null:
			hand.free()
		if _task is Node:
			_task.free()
		quit(0)
		return true
	waited += 1
	if waited > 20000:
		return _fail("waited too long")
	if (steps[0] as Callable).call():
		steps.pop_front()
		waited = 0
	return failed


func _plan() -> void:
	if what != "lists":
		steps.append(_at.bind(30))
		steps.append(_fill)
	match what:
		"members":
			_scene("S1 standing", 0, 0, 0, false)
			_scene("S2 walking", 1, 0, 0, false)
			_scene("S3 one in a hundred walking", 100, 0, 0, false)
			_scene("S4 one came and one went a tick", 0, 0, 0, true)
			steps.append(_order.bind(0, 0, 0, false))
			steps.append(_reads)
			steps.append(_same)
			steps.append(_hand_made)
			steps.append(_hand_moves.bind("S2 by hand", 1))
			steps.append(_hand_moves.bind("S3 by hand", 100))
		"viewers":
			_scene("S5 a one-line view each", 0, 0, 0, false)
			steps.append(_godot_frames)
			steps.append(_same)
		"keepers":
			_scene("S2 walking, a list held by each", 0, 0, 0, false)
			steps.append(_spoil)
			steps.append(_same)
		"events":
			_scene("S6 an event each a tick", 0, 1, 0, false)
			_scene("S6 a field's change each a tick", 0, 0, 1, false)
			if csharp:   # in GDScript one emission of Godot's, which calls each itself
				_scene("S6 one event a tick, which all hear", 0, 0, 0, false, true)
			steps.append(_heard)
			steps.append(_same)
		"lists":
			for name: String in (["floats", "places", "whole"] if csharp else ["floats", "places", "flat", "numbers", "colors", "typed", "signs"]):
				steps.append(_none.bind(name))
				steps.append(_list.bind(name))


func _scene(label: String, walk: int, shout: int, beat: int, churn: bool, ring := false) -> void:
	steps.append(_order.bind(walk, shout, beat, churn, ring))
	steps.append(_whole.bind(label))
	steps.append(_split.bind(label))
	if churn:
		return
	steps.append(_between.bind(label))


# The commands' names are the class's and the function's
func _tell(fn: String, values: Array) -> void:
	var ids: PackedStringArray = str(runner._by_entity.find_key(crowd)).split(":")
	if not runner.command_raw("Crowd_" + fn, int(ids[0]), int(ids[1]), values):
		_fail("the crowd didn't take " + fn)


# The match was opened in Godot's own time. From here each frame is the test's, so every run fills it, and ends, at the
# same tick, and what it shows can be compared with another's
func _at(tick: int) -> bool:
	runner._process(SHORT)
	return runner.packet.tick >= tick


func _fill() -> bool:
	if waited == 1:
		_tell("Fill" if csharp else "fill", [count, what == "viewers", what == "keepers"])
	samples.clear()
	_parts(DT)
	if runner._by_entity.size() < count + 1:
		return false
	_say("S4 all come in one tick", "the frame that shows them", ["game due", "read due", "show due"])
	return true


func _order(walk: int, shout: int, beat: int, churn: bool, ring := false) -> bool:
	if waited == 1:
		_tell("Order" if csharp else "order", [walk, shout, beat, churn] + ([ring] if csharp else []))
	runner._process(DT)
	return waited >= 60


func _sample(name: String, value: float) -> void:
	if not samples.has(name):
		samples[name] = PackedFloat64Array()
	samples[name].append(value)


# The runner's whole frame, a tick in each
func _whole(label: String) -> bool:
	var allocated: int = hand.call("Allocated") if csharp else 0
	var began := Time.get_ticks_usec()
	runner._process(DT)
	_sample("runner", Time.get_ticks_usec() - began)
	if csharp:
		_sample("managed", hand.call("Allocated") - allocated)
	if waited < frames:
		return false
	_say(label, "the runner's whole frame", ["runner", "managed"])
	return true


# ...and its parts, as PurrRunner._process calls them: the match's frame with the packet's writing, the packet's reading,
# and the showing
func _parts(delta: float) -> bool:
	var size := runner.get_viewport().get_visible_rect().size
	var tick := runner.packet.tick
	var began := Time.get_ticks_usec()
	runner.simulation.frame(delta, size.x, size.y)
	var framed := Time.get_ticks_usec()
	runner._status_dirty = true
	var step: Array = runner.simulation.view_step()
	var read := Time.get_ticks_usec()
	if step.is_empty() or not bool(step[0]) or not bool(step[1]):
		_fail("the view stopped: " + runner.simulation.last_error())
		return false
	runner.packet._set_header(runner.simulation, runner.schema, int(step[2]), int(step[3]), float(step[4]), bool(step[5]))
	runner._apply_step(step)
	var shown := Time.get_ticks_usec()
	var due := runner.packet.tick - tick
	if due > 1:
		return false
	var which := " due" if due == 1 else ""
	_sample("game" + which, framed - began)
	_sample("read" + which, read - framed)
	_sample("show" + which, shown - read)
	return due == 1


func _split(label: String) -> bool:
	_parts(DT)
	if waited < frames:
		return false
	_say(label, "a frame with a tick due", ["game due", "read due", "show due"])
	return true


func _between(label: String) -> bool:
	_parts(SHORT)
	if waited < frames:
		return false
	_say(label, "a frame with none due", ["game", "read", "show"])
	return true


func _nodes() -> Array:
	return runner._by_entity.values().filter(func(n: Node) -> bool: return n != crowd)


func _of(node: Node, field: String) -> Variant:
	return node.get(field.to_pascal_case() if csharp else field)


# A plain script that reads one field of each member a frame: from an array it keeps, and finding them again
func _reads() -> bool:
	runner._process(DT)
	if csharp:
		if waited == 1:
			var found: Array[Node] = []
			found.assign(_nodes())
			hand.call("Know", found)
		_sample("kept in an array", hand.call("Read") / 1000.0)
		_sample("Match.FindAll", hand.call("Find") / 1000.0)
	else:
		if waited == 1:
			hand_gd = load("res://tests/members/hand.gd").new()
			hand_gd.members = _nodes()
		_sample("kept in an array", hand_gd.read())
		_sample("Simulated.find_all", hand_gd.find())
	if waited < mini(frames, 60):
		return false
	_say("S7 plain reads", "one field of each", ["kept in an array", "Match.FindAll", "Simulated.find_all"])
	return true


# GDScript's own view is `_process`, which Godot calls: what its last frame's took, with nothing of the runner's in it
func _godot_frames() -> bool:
	if csharp:
		if waited == 1:
			var found: Array[Node] = []
			found.assign(_nodes())
			hand.call("Know", found)
		_sample("by hand", hand.call("Views") / 1000.0)
		if waited < frames:
			return false
		_say("S5 by hand", "the views' line from an array", ["by hand"])
		return true
	_sample("nodes' _process", last.at - first.at)
	if waited < frames:
		return false
	_say("S5 by Godot", "Godot's frame with their _process", ["nodes' _process"])
	return true


func _hand_made() -> bool:
	var under := Node3D.new()
	under.name = "Plain"
	root.add_child(under)
	var mesh := MeshInstance3D.new()
	mesh.mesh = BoxMesh.new()
	var top := Node3D.new()
	top.add_child(mesh)
	mesh.owner = top
	var scene := PackedScene.new()
	scene.pack(top)
	top.free()
	var began := Time.get_ticks_usec()
	for i in count:
		var node := scene.instantiate() as Node3D
		places.append(Vector3(i % 100 * 2.0, 0.0, 20.0 + i / 100 * 2.0))
		node.position = places[i]
		under.add_child(node)
		plain.append(node)
	_sample("made and added", Time.get_ticks_usec() - began)
	_say("S4 by hand", "as many plain nodes of two", ["made and added"])
	if csharp:
		hand.call("Make", under, scene, count)
	return true


func _hand_moves(label: String, every: int) -> bool:
	for i in range(0, count, every):
		places[i] += Vector3(0.0, 0.0, 0.01)
	var began := Time.get_ticks_usec()
	for i in range(0, count, every):
		plain[i].position = places[i]
	_sample("GDScript", Time.get_ticks_usec() - began)
	if csharp:
		_sample("C#", hand.call("Move", every) / 1000.0)
	if waited < frames:
		return false
	_say(label, "plain nodes moved from an array", ["GDScript", "C#"])
	return true


# Every shout and every beat heard once: a tick's are heard in the frame it is shown in
func _heard() -> bool:
	for what_of: Array in [["heard", "shouts"], ["felt", "beats"]] + ([["rung", "rings"]] if csharp else []):
		var ticks := -1
		for member in _nodes():
			var heard := int(_of(member, what_of[0]) if csharp else member.get("_" + what_of[0]))
			if ticks < 0:
				ticks = heard
			if heard != ticks or heard < 100 or (what_of[0] == "felt" and heard != int(_of(member, "beats"))):
				_fail("a member heard %d of its %s and another %d" % [heard, what_of[1], ticks])
				return true
		print("heard: %d ticks' %s by each of %d members" % [ticks, what_of[1], count])
	return true


# A worker's list (lists.gd, Lists.cs): what the runner takes to hand it to the code that waits for it, with what was made
var _task: Object   # a SimulatedTask, or the C# half's Asked
var _asked := false


func _start(name: String, length: int) -> void:
	if csharp:
		if _task == null:
			_task = load("res://tests/members/Asked.cs").new()
		_task.call("Start", name, length)
	else:
		_task = load("res://tests/members/lists.gd")._start(name, length)


# Whether it came in this frame, and how long that took the runner. The match's frame hands work to its threads
func _taken() -> int:
	runner.simulation.frame(SHORT, 0.0, 0.0)
	var began := Time.get_ticks_usec()
	runner._jobs._finish_work()
	var took := Time.get_ticks_usec() - began
	return took if (_task.call("Came") if csharp else _task.get("finished")) else -1


func _right(name: String, length: int) -> bool:
	if csharp:
		return _task.call("Right")
	var made: Variant = Callable(load("res://tests/members/lists.gd"), name).call(length)
	return typeof(_task.value) == typeof(made) and _task.value == made and (not made is Array or made.is_same_typed(_task.value))


func _none(name: String) -> bool:
	if waited == 1:
		_start(name, 0)
	if _taken() < 0:
		return false
	if not _right(name, 0):
		_fail("the worker %s was asked for none, and gave another list" % name)
	return true


func _list(name: String) -> bool:
	if not _asked:
		_start(name, count)
		_asked = true
		return false
	var took := _taken()
	if took < 0:
		return false
	_asked = false
	_sample("taken", took)
	if samples["taken"].size() < frames / 4:
		return false
	if not _right(name, count):
		_fail("the worker %s gave another list than its function makes" % name)
		return true
	if csharp:
		_sample("copied by hand", _task.call("Copied") / 1000.0)
	else:
		var from := PackedByteArray()
		from.resize(count * 4)
		var began := Time.get_ticks_usec()
		var _to := from.to_float32_array()
		_sample("copied by hand", Time.get_ticks_usec() - began)
	_say("a worker's list, " + name, "the frame it is taken in", ["taken", "copied by hand"])
	return true


# What the scene shows, as one number: the same run of any build of the runner prints the same
func _marks_of(keeper: Node) -> Array:
	return Array(hand.call("Marks", keeper)) if csharp else Array(keeper.marks)


# A script of this machine that changes the match's lists: the next change of each row puts them right
func _spoil() -> bool:
	for keeper in _nodes():
		if csharp:
			hand.call("Spoil", keeper)
		else:
			match int(keeper.number) % 5:
				0: keeper.marks[int(keeper.number) % 16] = -1
				1: keeper.marks.append(-1)
				2: keeper.marks.resize(3)
				3: keeper.marks.clear()
				4: keeper.marks = [-1] as Array[int]
	return true


func _same() -> bool:
	runner._process(DT)
	if waited < 5:
		return false
	var rows := []
	for member in _nodes():
		var node := member as Node3D
		var number := int(_of(member, "number"))
		var steps := int(_of(member, "steps"))
		var home := Vector3(number % 100 * 2.0, 0.0, 20.0 + number / 100 * 2.0)
		if not node.global_position.is_equal_approx(home + Vector3(0.0, 0.0, 0.01 * steps)) and absf(node.global_position.z - home.z - 0.01 * steps) > 0.02:
			_fail("member %d walked %d steps and is shown at %s" % [number, steps, node.global_position])
			return true
		if what == "keepers" and _marks_of(member) != range(number, number + 16):
			_fail("keeper %d holds %s" % [number, _marks_of(member)])
			return true
		# A keeper still walks, and is shown between two ticks, how far by the time the match was opened at
		var place = node.basis if what == "keepers" else node.global_transform
		rows.append([number, steps, _of(member, "walking"), _of(member, "health"), place, node.visible])
	rows.sort_custom(func(a: Array, b: Array) -> bool: return a[0] < b[0])
	print("shown: tick %d, %d members, %d" % [runner.packet.tick, rows.size(), hash(rows)])
	return true


func _say(label: String, of: String, names: Array) -> void:
	var said := PackedStringArray()
	for name: String in names:
		if not samples.has(name):
			continue
		var sorted: PackedFloat64Array = samples[name]
		sorted.sort()
		var n := sorted.size()
		said.append("%s %.1f / %.1f" % [name, sorted[ceili(n * 0.5) - 1], sorted[ceili(n * 0.95) - 1]])
	samples.clear()
	print("[measured] %s, %s, %d nodes, %s (us, p50 / p95): %s" % [
		label, "C#" if csharp else "GDScript", count, of, ", ".join(said)])


func _fail(why: String) -> bool:
	printerr("FAIL: " + why)
	failed = true
	quit(1)
	return false
