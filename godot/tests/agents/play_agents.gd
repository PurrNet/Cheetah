## Plays the rig of who simulated code tells the way (rig.tscn, the main scene of purr_godot_agents' copy of the demo, its
## scripts GDScript's or C#'s), then has Godot's own NavigationAgent3D walk the same scene by the same code, and holds each
## walk of the match to that one: how long, along what, and what each said on its way. This machine's own code asks one too
## (watch.gd). Then who meets whom (passer.gd, flyer.gd): round each other, or through. And what's in the way: a door and a gate
## that shut and open, a crate, posts and a truck. And who goes over a gap: along a link, by a leap, round one that's shut, and by
## the links of a scene that code makes, which are where Godot has an instance's own.
extends SceneTree

const TICK := 1.0 / 60.0
const ENOUGH := 2600   # ticks: each walker is at its last goal
const OPENED: Array[int] = [400, 501, 701, 1001, 1501]   # when the gate, the door or the way over the gap has just changed: whoever has no way to its goal looks again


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
	var links: Array[Vector3] = []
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
		agent.link_reached.connect(func(at: Dictionary) -> void:
			told.append(Vector3(5, ticks, leg))
			links.append(at.link_entry_position)
			links.append(at.link_exit_position))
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
var map_was := -1   # the iteration Godot's map was at as its agents wait for it, and since when
var map_since := 0
var stage := 0
var held := 0   # the tick the plain code's change was seen refused in
var shut: Array[bool] = []   # what the door's own node showed, in turn, and the gate's
var gate: Array[bool] = []
var way: Array[bool] = []   # ...and that of the way over the gap
var ways := {"Way": [] as Array[bool], "Arm/Over": [] as Array[bool], "Ferry/Plank": [] as Array[bool]}   # ...and those of the scene code makes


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
		for walker: Node3D in current_scene.get_children().filter(func(n: Node) -> bool: return n.name in ["Plain", "Fine", "Ledge", "Stray", "Dry", "Crosser"]):
			var agent := walker.get_node("PurrNavigationAgent3D")
			var its := {"at": walker.position, "goals": _of(walker, "goals"), "speed": _of(walker, "speed"), "strays": _of(walker, "strays"), "narrows": _of(walker, "narrows")}
			for setting in ["path_desired_distance", "target_desired_distance", "path_max_distance", "path_height_offset", "navigation_layers"]:
				its[setting] = _of(agent, setting)
			walks[walker.name] = its
	if runner.packet == null:
		return false
	_shown(shut, current_scene.get_node("Door/Block").affect_navigation_mesh)
	_shown(gate, current_scene.get_node("Gate").enabled)
	_shown(way, current_scene.get_node("Bridge/Way").enabled)
	for path: String in ways:
		var link := _span().get_node(path) if _span() != null else null
		if link != null:
			_shown(ways[path], link.enabled)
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
		_over_gaps(watch)
		var beside := Node3D.new()
		current_scene.add_child(beside)
		_over_a_made_one(beside)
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
	if not twins.is_empty() and _map_stands():
		for twin: Twin in twins.values():
			twin.step()
	return false


# Godot makes its map anew on threads of its own, and an agent under way plans again when that's done: they set out once it
# has stood still for a moment, however busy the machine is
func _map_stands() -> bool:
	if map_since < 0:
		return true
	var now := NavigationServer3D.map_get_iteration_id(root.find_world_3d().navigation_map)
	if now != map_was:
		map_was = now
		map_since = Time.get_ticks_msec()
	elif Time.get_ticks_msec() - map_since > 250:
		map_since = -1
	return map_since < 0


func _check(is_so: bool, what: String) -> void:
	if not is_so:
		failures.append(what)


# What each was told but the corners it passed: Godot's path has one at every polygon it goes into, the match's where it turns.
# (Nor what it was told as a way opened elsewhere, which nothing does beside Godot's: those of the scene code makes too, as Strider's
# next leg begins, and as that's freed)
func _kinds(told: Array) -> Array:
	var opened := OPENED + ([_of(current_scene.get_node("Maker"), "freed") + 1] as Array[int])
	var legs: Array = _of(current_scene.get_node("Strider"), "told")
	for leg in 4:
		opened.append(int(legs.filter(func(one: Vector3) -> bool: return one.z == leg)[0].y) + 1)
	return told.filter(func(one: Vector3) -> bool: return int(one.y) not in opened).map(func(one: Vector3) -> int: return int(one.x)).filter(func(kind: int) -> bool: return kind != 2)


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
	var links: Array = _of(walker, "links")
	_check(links.size() == twin.links.size() and _apart(links, twin.links) < 0.01 and links.is_empty() == (name != "Crosser"), "%s was told of links %s, and Godot's agent of %s" % [name, links, twin.links])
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


func _over_gaps(watch: Node) -> void:
	# A leap begins in the tick after it's told to, goes on in every one, and comes down where the link leads
	var leaper := current_scene.get_node("Leaper")
	var trail: Array = _of(leaper, "trail")
	var starts: Array = _of(leaper, "starts")
	var leaps := starts.map(func(at: Vector3) -> int: return trail.find(at))
	var landed: Array = _of(leaper, "landed")
	var exits: Array = _of(leaper, "exits")
	print("Leaper leapt in %s, landed in %s at %s, and was to at %s" % [leaps, landed, landed.map(func(i: int) -> Vector3: return trail[i]), exits])
	_check(leaps.size() == 2 and not -1 in leaps and landed.size() == 2 and leaper.position.distance_to(Vector3(1592, 0, 0)) < 1.1, "Leaper leapt in %s, landed in %s, and is at %s" % [leaps, landed, leaper.position])
	for i in mini(leaps.size(), landed.size()):
		var steps := range(leaps[i] - 3, landed[i] + 4).map(func(k: int) -> Vector3: return trail[k + 1] - trail[k])
		var pace: float = absf(exits[i].x - trail[leaps[i]].x) / 0.8 * TICK
		_check(steps.all(func(step: Vector3) -> bool: return absf(step.x) > 0.06) and absf(steps[3].y - (9.8 * 0.4 - 9.8 * TICK) * TICK) < 0.001 and absf(absf(steps[3].x) - pace) < 0.001,
			"Leaper's steps as it leapt were %s" % [steps])
		_check(absi(landed[i] - leaps[i] - 48) <= 2 and trail[landed[i]].distance_to(exits[i]) < 0.35, "Leaper landed at %s in tick %d, and leapt for %s in tick %d" % [trail[landed[i]], landed[i], exits[i], leaps[i]])
	var cheers: Array = _of(leaper, "_heard")
	_check(cheers.size() == 2 and cheers.all(func(one: Array) -> bool: return str(one[0]) == "Pit"), "Leaper's own node heard %s" % [cheers])
	_check(_of(leaper, "over") == [1, 1], "Leaper went over the pit's link, told by its path, in %s" % [_of(leaper, "over")])
	# Round by the longer way, as the short one is shut before it's there, and back by that once it's open
	var turner := current_scene.get_node("Turner")
	_check(way == [true, false, true], "the way's node showed %s" % [way])
	var over := []
	trail = _of(turner, "trail")
	for i in range(1, trail.size()):
		if (trail[i].x > 1700) != (trail[i - 1].x > 1700):
			over.append([i + 10, trail[i].z])
	print("Turner went over the gap in %s" % [over])
	_check(over.size() == 2 and absf(over[0][1] - 10) < 0.6 and absf(over[1][1] + 4) < 0.6 and turner.position.distance_to(Vector3(1692, 0, -4)) < 1.1, "Turner went over the gap in %s, and is at %s" % [over, turner.position])
	var said: Array = _of(watch, "links").map(func(one: Array) -> Array: return [str(one[0]), str(one[1]), one[2].snappedf(0.1), one[3].snappedf(0.1), one[4], one[5]])
	said.sort_custom(func(a: Array, b: Array) -> bool: return a[0] < b[0])
	var wanted := [["Crosser", "Step", Vector3(1497.5, 0, 0), Vector3(1502.5, 2, 0), 1, true], ["Crosser", "Step", Vector3(1502.5, 2, 0), Vector3(1497.5, 0, 0), 1, true],
		["Turner", "Bridge", Vector3(1697.5, 0, 10), Vector3(1702.5, 0, 10), 1, false], ["Turner", "Way", Vector3(1702.5, 0, -4), Vector3(1697.5, 0, -4), 1, true]]
	_check(said == wanted, "a plain script heard of links %s" % [said])


# What code made of span.tscn, while it's there
func _span() -> Node:
	return current_scene.get_children().filter(func(n: Node) -> bool: return n.scene_file_path.ends_with("span.tscn")).pop_back()


# By the ways of a scene that code makes, each while it's the only one that's open: where Godot has the ends of one it puts there
# itself. Round what that has in the way, and up to the gap and no further once the scene is freed
func _over_a_made_one(beside: Node3D) -> void:
	_check(_span() == null, "the scene code made is still there")
	_check(ways["Way"].slice(-4) == [false, true, false, true] and ways["Arm/Over"] == [false, true, false] and ways["Ferry/Plank"] == [false, true, false], "the made ways' nodes showed %s" % ways)
	var own := load("res://tests/agents/span.tscn").instantiate() as Node3D
	own.set_script(null)
	own.get_node("Ferry").set_script(null)
	own.transform = Transform3D(current_scene.get_node("Maker").basis * own.basis, current_scene.get_node("Maker").position)
	beside.add_child(own)
	own.get_node("Ferry").global_position.z += 1
	var wanted := []
	for path: String in ways:
		var ends := [own.get_node(path).get_global_start_position(), own.get_node(path).get_global_end_position()]
		if path == "Arm/Over":
			ends.reverse()   # (on its way home)
		wanted.append_array(ends)
	var strider := current_scene.get_node("Strider")
	var links: Array = _of(strider, "links")
	print("Strider went over the gap by %s" % [links])
	_check(links.size() == 6 and _apart(links, wanted) < 0.01, "Strider went over the gap by %s, and Godot's own are at %s" % [links, wanted])
	var block := own.get_node("Arm/Block") as NavigationObstacle3D
	var within := AABB(block.global_transform * block.vertices[0], Vector3.ZERO)
	for corner in block.vertices:
		within = within.expand(block.global_transform * corner)
	own.free()
	var trail: Array = _of(strider, "trail")
	var near := [INF, INF]   # before that, and after
	for i in trail.size():
		var after := int(i + 10 > _of(current_scene.get_node("Maker"), "freed"))   # (it starts in tick 10)
		near[after] = minf(near[after], Vector2(maxf(maxf(within.position.x - trail[i].x, trail[i].x - within.end.x), 0), maxf(maxf(within.position.z - trail[i].z, trail[i].z - within.end.z), 0)).length())
	print("...within %.3f m of what was in the way, and then %.3f m, and is at %s" % (near + [strider.position]))
	_check(near[0] > 0.45 and near[0] < 0.8 and near[1] < 0.01, "Strider came within %.3f m of what's at %s, and within %.3f m once that's gone" % [near[0], within, near[1]])
	_check(strider.position.distance_to(Vector3(1802.5, 0, 0)) < 1.0, "Strider is at %s once its last way is gone" % strider.position)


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
