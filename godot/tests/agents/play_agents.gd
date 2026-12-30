## Plays the rig of who simulated code tells the way (rig.tscn, the main scene of purr_godot_agents' copy of the demo, its
## scripts GDScript's or C#'s), then has Godot's own NavigationAgent3D walk the same scene by the same code, and holds each
## walk of the match to that one: how long, along what, and what each said on its way. This machine's own code asks one too
## (watch.gd). Then who meets whom (passer.gd, flyer.gd): round each other, or through. And what's in the way: a door and a gate
## that shut and open, a crate, posts and a truck.
extends SceneTree

const TICK := 1.0 / 60.0
const ENOUGH := 2600   # ticks: each walker is at its last goal
const OPENED: Array[int] = [501, 701, 1001, 1501]   # when the gate or the door has just changed: whoever has no way to its goal looks again


class Heard extends Logger:
	var errors: Array[String] = []

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _editor_notify: bool,
			_error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		errors.append(rationale if rationale != "" else code)


## walker.gd's code, for a node of Godot's with a NavigationAgent3D, a step a physics frame
class Twin:
	var node := Node3D.new()
	var agent := NavigationAgent3D.new()
	var of: Dictionary
	var ticks := 0
	var leg := -1
	var trail: Array[Vector3] = []
	var told: Array[Vector3] = []
	var corners: Array[Vector3] = []
	var ends: Array[Vector3] = []
	var reachable: Array[bool] = []
	var done := false

	func _init(its: Dictionary, settings: Node) -> void:
		of = its
		node.position = its.at
		for setting in ["path_desired_distance", "target_desired_distance", "path_max_distance", "path_height_offset", "navigation_layers"]:
			agent.set(setting, its[setting])
		node.add_child(agent)
		agent.path_changed.connect(func() -> void: told.append(Vector3(1, ticks, leg)))
		agent.waypoint_reached.connect(func(at: Dictionary) -> void:
			told.append(Vector3(2, ticks, leg))
			corners.append(at.position))
		agent.target_reached.connect(func() -> void: told.append(Vector3(3, ticks, leg)))
		agent.navigation_finished.connect(func() -> void: told.append(Vector3(4, ticks, leg)))
		settings.add_child(node)

	func step() -> void:
		ticks += 1
		if ticks < 10 or done:
			return
		if ticks == of.strays:
			node.position += Vector3(0, 0, 4)
		if ticks == of.narrows:
			agent.set_navigation_layer_value(4, false)
		if agent.is_navigation_finished():
			if leg + 1 >= of.goals.size():
				done = true
				return
			leg += 1
			agent.target_position = of.goals[leg]
			ends.append(agent.get_final_position())
			reachable.append(agent.is_target_reachable())
		node.position = node.position.move_toward(agent.get_next_path_position(), of.speed * TICK)
		trail.append(node.position)


var failures := PackedStringArray()
var heard := Heard.new()
var walks := {}   # a walker's name: how it started
var twins := {}
var stage := 0
var held := 0   # the tick the plain code's change was seen refused in
var shut: Array[bool] = []   # what the door's own node showed, in turn, and the gate's
var gate: Array[bool] = []


func _initialize() -> void:
	OS.add_logger(heard)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# A script's variable, by its name in GDScript or in C#
func _of(node: Node, field: String) -> Variant:
	var held_: Variant = node.get(field)
	if held_ == null:
		held_ = node.get(field.to_pascal_case())
	return node.Listed(field.to_pascal_case()) if held_ == null else held_


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner != null and runner.error != "":
		return _done("PurrRunner failed: " + runner.error)
	if runner == null or current_scene == null:
		return false
	if walks.is_empty():
		for walker: Node3D in current_scene.get_children().filter(func(n: Node) -> bool: return n.name in ["Plain", "Fine", "Ledge", "Stray", "Dry"]):
			var agent := walker.get_node("PurrNavigationAgent3D")
			var its := {"at": walker.position, "goals": _of(walker, "goals"), "speed": _of(walker, "speed"), "strays": _of(walker, "strays"), "narrows": _of(walker, "narrows")}
			for setting in ["path_desired_distance", "target_desired_distance", "path_max_distance", "path_height_offset", "navigation_layers"]:
				its[setting] = _of(agent, setting)
			walks[walker.name] = its
	if runner.packet == null:
		return false
	_shown(shut, current_scene.get_node("Door/Block").affect_navigation_mesh)
	_shown(gate, current_scene.get_node("Gate").enabled)
	var watch := current_scene.get_node("Watch")
	if stage == 0 and runner.packet.tick > 200:
		stage = 1
		heard.errors.clear()
		watch.set("changes" if watch.get("changes") != null else "Changes", true)
		held = runner.packet.tick
	if stage == 1 and runner.packet.tick > held + 20:
		stage = 2
		_refused()
	if stage < 2 or runner.packet.tick < ENOUGH:
		return false
	if stage == 2:
		stage = 3
		_asked(watch)
		_bodies()
		_meetings(watch)
		_in_the_way()
		var beside := Node3D.new()
		current_scene.add_child(beside)
		for name: String in walks:
			twins[name] = Twin.new(walks[name], beside)
		Engine.physics_ticks_per_second = 2400   # (what a step moves is a tick's, whatever this is)
		Engine.max_physics_steps_per_frame = 40
	if twins.values().all(func(twin: Twin) -> bool: return twin.done or twin.ticks > 3000):
		for name: String in walks:
			_same(name, current_scene.get_node(name), twins[name])
		return _done()
	return false


func _physics_process(_delta: float) -> bool:
	for twin: Twin in twins.values():
		twin.step()
	return false


func _check(is_so: bool, what: String) -> void:
	if not is_so:
		failures.append(what)


# What each was told but the corners it passed: Godot's path has one at every polygon it goes into, the match's where it turns.
# (Nor what it was told as a way opened elsewhere, which nothing does beside Godot's)
func _kinds(told: Array) -> Array:
	return told.filter(func(one: Vector3) -> bool: return int(one.y) not in OPENED).map(func(one: Vector3) -> int: return int(one.x)).filter(func(kind: int) -> bool: return kind != 2)


func _apart(some: Array, others: Array) -> float:
	var most := 0.0
	for i in mini(some.size(), others.size()):
		most = maxf(most, some[i].distance_to(others[i]))
	return most


func _same(name: String, walker: Node, twin: Twin) -> void:
	var trail: Array = _of(walker, "trail")
	var told: Array = _of(walker, "told")
	var ends: Array = _of(walker, "ends")
	var corners: Array = _of(walker, "corners")
	var apart := _apart(trail, twin.trail)
	print("%s: %d ticks, Godot's %d; at most %.3f m apart" % [name, trail.size(), twin.trail.size(), apart])
	_check(twin.done and absi(trail.size() - twin.trail.size()) <= maxi(2, twin.trail.size() / 50), "%s walked for %d ticks, and Godot's agent for %d" % [name, trail.size(), twin.trail.size()])
	_check(_kinds(told) == twin.told.map(func(one: Vector3) -> int: return int(one.x)).filter(func(kind: int) -> bool: return kind != 2), "%s was told %s, and Godot's agent %s" % [name, told, twin.told])
	_check(ends.size() == twin.ends.size() and _apart(ends, twin.ends) < 0.01, "%s's paths end at %s, and Godot's agent's at %s" % [name, ends, twin.ends])
	_check(Array(_of(walker, "reachable")) == Array(twin.reachable), "%s could reach %s, and Godot's agent %s" % [name, _of(walker, "reachable"), twin.reachable])
	_check(corners.size() >= ends.size() and corners[-1].distance_to(twin.corners[-1]) < 0.01, "%s passed %s, and Godot's agent %s" % [name, corners, twin.corners])
	# (round the mud they may go two ways of the same cost)
	_check(apart < (0.001 if name == "Stray" else 2.0), "%s was %.3f m from where Godot's agent was" % [name, apart])


func _refused() -> void:
	_check(heard.errors.size() == 2 and ("target_position" in heard.errors[0] or "TargetPosition" in heard.errors[0])
			and ("path_max_distance" in heard.errors[1] or "PathMaxDistance" in heard.errors[1])
			and heard.errors.all(func(said: String) -> bool: return "Fine's PurrNavigationAgent3D" in said and ("send a command" in said or "[Command]" in said)),
			"a plain script's changes of an agent said %s" % [heard.errors])


func _asked(watch: Node) -> void:
	_check(_of(watch, "walking") > 1000 and _of(watch, "wrong").is_empty(), "a plain script read an agent in %d frames, and found that %s" % [_of(watch, "walking"), _of(watch, "wrong")])
	var told: Array = _of(current_scene.get_node("Fine"), "told")
	for kind in 4:
		var times := told.filter(func(one: Vector3) -> bool: return int(one.x) == kind + 1).size()
		_check(_of(watch, "heard")[kind] == times, "a plain script heard signal %d of an agent's %d times, and the match %d" % [kind + 1, _of(watch, "heard")[kind], times])


func _bodies() -> void:
	# The mud isn't of its layers, so it only gets as near to its goal as the wall, and is told it's there only at home
	var guard := current_scene.get_node("Guard")
	var arrivals: int = _of(guard, "arrivals")
	_check(arrivals >= 20 and absi(_of(guard, "_cheers") - arrivals / 2) <= 1, "Guard ended its way %d times, and heard it was there %d times" % [arrivals, _of(guard, "_cheers")])
	_check(guard.position.x > -16 and guard.position.x < -4 and absf(guard.position.y - 1) < 0.05 and absf(guard.position.z + 15) < 0.2, "Guard is at %s" % guard.position)
	var rider := current_scene.get_node("Rider")
	var raft: Vector3 = current_scene.get_node("Raft").position
	_check(raft.distance_to(Vector3(102, 5, 40)) < 0.01, "Raft is at %s" % raft)
	# ...and one that code made
	var riders := current_scene.get_children().filter(func(n: Node) -> bool: return n == rider or "Crew" in n.name or n.scene_file_path.ends_with("crew.tscn"))
	_check(riders.size() == 2, "there are %d riders" % riders.size())
	for one: Node in riders:
		_check(_of(one, "arrivals") >= 18 and _of(one, "off") < 0.01, "%s was there %d times, and up to %.3f m off the deck" % [one.name, _of(one, "arrivals"), _of(one, "off")])


# Two that go straight at each other pass as far apart as both are wide where they avoid others, the one that matters more
# without turning, and straight through each other by the same code where they don't, or are on no layer the other minds
func _meetings(watch: Node) -> void:
	for pair: Array in [["Meets0", "Meets1", 1.5], ["Through0", "Through1", 0.0], ["Keeps", "Yields", 1.0], ["Unseen0", "Unseen1", 0.0], ["Flyer0", "Flyer1", 1.0]]:
		var nodes := pair.slice(0, 2).map(func(name: String) -> Node: return current_scene.get_node(name))
		var trails := nodes.map(func(one: Node) -> Array: return _of(one, "trail"))
		var nearest := INF
		for i in mini(trails[0].size(), trails[1].size()):
			nearest = minf(nearest, trails[0][i].distance_to(trails[1][i]))
		var asides := trails.map(func(trail: Array) -> float: return trail.reduce(func(most: float, at: Vector3) -> float:
			return maxf(most, Vector2(at.y - trail[0].y, at.z - trail[0].z).length()), 0.0))
		print("%s and %s came within %.3f m, %.3f m and %.3f m aside" % [pair[0], pair[1], nearest, asides[0], asides[1]])
		_check(nearest > pair[2] - 0.05 and (pair[2] > 0 or nearest < 0.1 and asides == [0.0, 0.0]), "%s and %s came within %s m of each other, %s m aside" % [pair[0], pair[1], nearest, asides])
		if pair[0] == "Meets0":
			_check(asides.min() > 0.2, "%s went %s m aside, and both make way" % [pair.slice(0, 2), asides])
		if pair[0] == "Keeps":
			_check(asides[0] < 0.001 and asides[1] > 0.8, "Keeps went %s m aside, and Yields %s m" % asides)
		for one: Node in nodes:
			_check(one.position.distance_to(_of(one, "to")) < 0.05, "%s is at %s, and went to %s" % [one.name, one.position, _of(one, "to")])
			if pair[2] == 0:
				_check(_of(one, "late") == 0, "%s was handed another tick's velocity in %s ticks" % [one.name, _of(one, "late")])
	_carries()
	# By Godot's docs' own pattern a node moves once a tick, whether it avoids others or not, and as it's told to or not to
	var stroller := current_scene.get_node("Stroller")
	var ticks: int = _of(stroller, "ticks")
	_check(ticks > 2000 and _of(stroller, "moves") == ticks and absf(stroller.position.x - 700 - ticks * TICK) < 0.05, "Stroller moved %d times in %d ticks, to %s" % [_of(stroller, "moves"), ticks, stroller.position])
	# This machine's code hears of each frame's
	var safe: Array = _of(watch, "safe")
	_check(safe.size() > 1000 and safe.any(func(one: Vector3) -> bool: return one.z != 0) and safe.all(func(one: Vector3) -> bool: return one.length() < 10.001),
		"a plain script heard %d times how Meets0 goes: %s" % [safe.size(), safe.slice(300, 310)])


# One that has obstacles on nodes under its own goes as straight and as fast as one that has none. (Godot's own agent is pushed
# by those: nothing there knows whose an obstacle is)
func _carries() -> void:
	var trails := ["Bare", "Carries"].map(func(name: String) -> Array: return _of(current_scene.get_node(name), "trail").map(
		func(at: Vector3) -> Vector3: return at - current_scene.get_node(name).position.snapped(Vector3(100, 0, 0))))
	var aside := 0.0
	for at: Vector3 in trails[1]:
		aside = maxf(aside, Vector2(at.y, at.z).length())
	print("Carries went %.3f m aside, and Bare's way to %.3f m" % [aside, _apart(trails[0], trails[1])])
	_check(trails[0].size() > 100 and absi(trails[0].size() - trails[1].size()) <= 1 and _apart(trails[0], trails[1]) < 0.001 and aside < 0.001,
		"Carries went %.3f m aside, up to %.3f m from where Bare was, in %d ticks and not %d" % [aside, _apart(trails[0], trails[1]), trails[1].size(), trails[0].size()])


func _shown(all: Array[bool], now: bool) -> void:
	if all.is_empty() or all[-1] != now:
		all.append(now)


func _in_the_way() -> void:
	_check(shut == [false, true, false] and gate == [false, true], "the door's node showed %s, and the gate's %s" % [shut, gate])
	# Through the door where it's open, by the wall's end where it's shut, and round the crate each time
	var caller := current_scene.get_node("Caller")
	var trail: Array = _of(caller, "trail")
	var door := current_scene.get_node("Door")
	var through := []
	var nearest := INF
	for i in trail.size():
		nearest = minf(nearest, _off_square(trail[i] - Vector3(1005, 0, 0)))
		if i > 0 and (trail[i].x > 1000) != (trail[i - 1].x > 1000):
			through.append([i + 10, trail[i].z])   # (it starts in tick 10)
	print("Caller crossed the wall in %s, and came within %.3f m of the crate" % [through, nearest])
	_check(through.size() == 4 and through.all(func(one: Array) -> bool:
		return one[1] > 4.0 if one[0] >= _of(door, "shuts") and one[0] < _of(door, "opens") else absf(one[1]) < 0.6),
		"Caller crossed the wall in %s, and the door was shut from %d to %d" % [through, _of(door, "shuts"), _of(door, "opens")])
	_check(through.any(func(one: Array) -> bool: return one[1] > 4.0) and nearest > 0.45 and caller.position.distance_to(Vector3(992, 0, 0)) < 1.1,
		"Caller is at %s, and came within %.3f m of the crate" % [caller.position, nearest])
	# Up to the gate while that's off, and while it's on another layer
	var visitor := current_scene.get_node("Visitor")
	var stood: Array = _of(visitor, "stood")
	var at := [Vector3(998, 0, 40), Vector3(1008, 0, 40), Vector3(1002, 0, 40), Vector3(992, 0, 40)]
	_check(stood.size() == 4 and range(4).all(func(i: int) -> bool: return stood[i].distance_to(at[i]) < 1.3), "Visitor stood at %s, and not at %s" % [stood, at])
	for name: String in ["Square", "Round", "Truck"]:
		var by := current_scene.get_node("By" + name)
		var way: Array = _of(by, "trail")
		var post := current_scene.get_node(name)
		var close := INF
		for i in way.size():
			var off: Vector3 = way[i] - (_of(post, "trail")[i] if name == "Truck" else post.position)
			close = minf(close, off.length() - 1.0 if name != "Square" else _off_square(off))
		print("By%s came within %.3f m of it" % [name, close])
		_check(close > 0.45 and close < 1.5 and by.position.distance_to(_of(by, "to")) < 0.05, "By%s came within %.3f m of it, and is at %s" % [name, close, by.position])
	var said: Vector3 = current_scene.get_node("Truck/KeepOut").velocity
	_check(said == Vector3(0, 0, 2), "Truck's obstacle showed %s" % said)


# How far a place is from a square of 2 m about the middle: from its side, or from its corner
func _off_square(at: Vector3) -> float:
	return Vector2(maxf(absf(at.x) - 1, 0), maxf(absf(at.z) - 1, 0)).length()


func _done(why := "") -> bool:
	if why != "":
		failures.append(why)
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   the match's agents walk as Godot's own do")
	quit(1 if not failures.is_empty() else 0)
	return true
