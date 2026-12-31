## Plays the rig of nodes that code disables (rig.tscn or rig2d.tscn, the main scene of purr_godot_disabled's copy of the
## demo) and looks at chosen ticks: a node whose `process_mode` is Disabled runs no tick, nor does what is under it, its
## bodies touch nothing, and each node shows the `process_mode` the match has.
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


func _deep() -> void:
	_ran(29, "Counter", 27, 29, "it is on")
	_ran(59, "Counter", 29, 31, "disabled in tick 30")
	_ran(59, "Counter/Tally", 29, 31, "its component stopped with it")
	_ran(120, "Counter", 88, 92, "on again since tick 60")
	_ran(120, "Counter/Tally", 88, 92, "its component with it")
	_ran(88, "Above/Under", 29, 31, "what it is under is disabled")
	_ran(120, "Above/Under", 58, 62, "on again with what it is under, since tick 90")
	_ran(88, "Above/Always", 86, 88, "Always runs under a disabled node")
	_ran(68, "@Mover", 39, 41, "put under a disabled node in tick 40")
	_ran(120, "@Mover", 88, 92, "taken from under it in tick 70")
	_ran(59, "Saved", 0, 0, "saved disabled")
	_ran(120, "Saved", 58, 62, "on since tick 60")
	_ran(120, "Plain/Kept", 0, 0, "the node above it, which the match has nothing of, is saved disabled")
	_ran(59, "Dozer", 30, 30, "it disabled itself in tick 30")
	_ran(120, "Dozer", 88, 92, "on again since tick 60")
	_ran(88, "@Guard", 0, 2, "made under a disabled node")
	_ran(120, "@Guard", 28, 33, "on with it, since tick 90")
	_ran(88, "@Sleeper", 0, 0, "its scene is saved disabled")
	_ran(120, "@Sleeper", 28, 32, "on since tick 90")
	_ran(88, "@Sleeper/Inner", 0, 0, "under a root saved disabled")
	_ran(120, "@Sleeper/Inner", 28, 32, "on with its root")
	_mode(28, "Counter", Node.PROCESS_MODE_INHERIT)
	_mode(59, "Counter", Node.PROCESS_MODE_DISABLED)
	_mode(120, "Counter", Node.PROCESS_MODE_INHERIT)
	_mode(59, "Above/Under", Node.PROCESS_MODE_INHERIT)
	_mode(120, "Above/Always", Node.PROCESS_MODE_ALWAYS)
	_mode(59, "Saved", Node.PROCESS_MODE_DISABLED)
	_mode(120, "Saved", Node.PROCESS_MODE_INHERIT)
	_mode(59, "Dozer", Node.PROCESS_MODE_DISABLED)
	_mode(59, "Ball", Node.PROCESS_MODE_DISABLED)
	_mode(88, "@Sleeper", Node.PROCESS_MODE_DISABLED)
	_mode(120, "@Sleeper", Node.PROCESS_MODE_INHERIT)
	_said(60, "read_back", Node.PROCESS_MODE_DISABLED)
	_said(60, "could", true)
	_said(60, "could_after", false)
	_said(29, "eye_sees", true)
	_said(88, "watch_sees", false)
	_said(88, "eye_sees", true)   # A RayCast under a disabled node looks no more, and has what it last met
	_said(120, "eye_sees", false)
	_y(28, "DoorBall", 4.6, 4.9, "it stands on the door")
	_y(88, "DoorBall", 0.3, 1.0, "the door's StaticBody3D went off with it")
	_y(28, "SavedDoorBall", 0.4, 4.0, "a body under a node saved disabled holds nothing up")
	_y(88, "ShelfBall", 0.4, 0.6, "it fell past a body under a root saved disabled")
	_y(88, "StaysBall", 4.6, 4.9, "its Disable Mode keeps a disabled body active")
	_ran(88, "@Pooled", 0, 0, "code made it disabled")
	_ran(120, "@Pooled", 28, 32, "on since tick 90")
	_y(33, "Ball", 18.5, 19.2, "it fell for half a second")
	_y(59, "Ball", 18.5, 19.2, "disabled, it hangs where it was")
	_y(120, "Ball", 7.5, 10.5, "on again, it falls on at the speed it had")
	_traps()


func _flat() -> void:
	_ran(88, "Above", 29, 31, "disabled in tick 30")
	_ran(88, "Above/Under", 29, 31, "with what it is under")
	_ran(120, "Above/Under", 58, 62, "on again since tick 90")
	_mode(59, "Above", Node.PROCESS_MODE_DISABLED)
	_said(29, "eye_sees", true)
	_said(88, "eye_sees", true)
	_said(120, "eye_sees", false)
	_y(28, "DoorBall", 165.0, 175.0, "it stands on the panel")
	_y(88, "DoorBall", 470.0, 490.0, "the panel went off with the node above it")
	_y(33, "Ball", 100.0, 140.0, "it fell for half a second")
	_y(88, "Ball", 100.0, 140.0, "disabled, it hangs where it was")
	_y(120, "Ball", 200.0, 490.0, "on again, it falls")
	_traps()


# Areas with a ball in them from the start, whose Monitoring is turned: what's in one goes as it's turned off, and comes as
# it's turned on
func _traps() -> void:
	_has(29, "Trap", {"came": 0, "went": 0}, "its Monitoring is saved off")
	_has(50, "Trap", {"came": 1, "went": 0}, "on since tick 30")
	_has(88, "Trap", {"came": 1, "went": 1}, "off since tick 60, whatever its mask is set to")
	_has(120, "Trap", {"came": 2, "went": 1}, "on again since tick 90")
	_has(29, "Snare", {"came": 1, "went": 0}, "its Monitoring is on")
	_has(50, "Snare", {"came": 1, "went": 1}, "its own code turned it off in tick 30")
	_has(88, "Snare", {"came": 2, "went": 1}, "its own code turned it on in tick 60")
	_has(120, "Snare", {"came": 2, "went": 2, "heard": 60}, "its own code turned it off in tick 90")
	_said(40, "trap_was", false)
	_said(40, "trap_is", true)


# A script's variable, by its name in GDScript or in C#
static func _of(node: Node, field: String) -> Variant:
	var held: Variant = node.get(field)
	return node.get(field.to_pascal_case()) if held == null else held


# How many ticks a node's code ran in. `@Name`: a node code made or moved, by its class
func _ran(tick: int, path: String, low: int, high: int, why: String) -> void:
	checks.append([tick, "%s: %s's ticks %d to %d" % [why, path, low, high],
		func(scene: Node) -> bool: return _at(scene, path) != null and _of(_at(scene, path), "ticks") >= low and _of(_at(scene, path), "ticks") <= high,
		func(scene: Node) -> String: return str(_of(_at(scene, path), "ticks")) if _at(scene, path) != null else "no such node"])


# What a node's fields are
func _has(tick: int, path: String, fields: Dictionary, why: String) -> void:
	for field: String in fields:
		checks.append([tick, "%s: %s's %s %s" % [why, path, field, fields[field]], func(scene: Node) -> bool: return _of(scene.get_node(path), field) == fields[field],
			func(scene: Node) -> String: return str(_of(scene.get_node(path), field))])


func _mode(tick: int, path: String, mode: int) -> void:
	checks.append([tick, "%s's process_mode %d" % [path, mode], func(scene: Node) -> bool: return _at(scene, path) != null and _at(scene, path).process_mode == mode,
		func(scene: Node) -> String: return str(_at(scene, path).process_mode) if _at(scene, path) != null else "no such node"])


func _said(tick: int, name: String, value: Variant) -> void:
	checks.append([tick, "Switch's %s %s" % [name, value], func(scene: Node) -> bool: return _of(scene.get_node("Switch"), name) == value,
		func(scene: Node) -> String: return str(_of(scene.get_node("Switch"), name))])


func _y(tick: int, path: String, low: float, high: float, why: String) -> void:
	checks.append([tick, "%s: %s's y between %s and %s" % [why, path, low, high],
		func(scene: Node) -> bool: return scene.get_node(path).global_position.y > low and scene.get_node(path).global_position.y < high,
		func(scene: Node) -> String: return str(scene.get_node(path).global_position)])


func _at(scene: Node, path: String) -> Node:
	if not path.begins_with("@"):
		return scene.get_node_or_null(path)
	var found := _named(scene, path.substr(1).get_slice("/", 0))
	return found if found == null or not "/" in path else found.get_node_or_null(path.get_slice("/", 1))


func _named(node: Node, name: String) -> Node:
	if name in String(node.name):
		return node
	for child in node.get_children():
		var found := _named(child, name)
		if found != null:
			return found
	return null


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
			print("%d of %d checks of disabled nodes hold" % [checks.size() - failures.size(), checks.size()])
		quit(0 if failures.is_empty() else 1)
	return false
