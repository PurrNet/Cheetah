## Builds the scenarios' scenes as one game, each a level of it, and plays each as a match of its own.
##   godot --headless --fixed-fps 60 --script res://harness/play_match.gd -- <scenarios, as play_engine.gd wrote them> <what it writes>
## A scenario the build refuses is said with its codes and left out, and the rest is built again. The match is paused and
## stepped a tick at a time, so that a frame shows a tick as it is, and nothing between two.
extends SceneTree

const Record := preload("res://harness/record.gd")
const STAGE := "res://stage.gd"
const LONG_MS := 20000   # A scene that hasn't come by then won't

var scenarios: Array = []
var said := {}   # name: {trace, warned}, {refused} or {broken}
var at := -1
var ticks := 0
var last := -1
var began := 0
var asked := false
var trace := {}
var runner: PurrRunner


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	scenarios = JSON.parse_string(FileAccess.get_file_as_string(args[0])).scenarios
	while not scenarios.is_empty():
		_stage()
		var build := PurrBuild.new()
		var ok := build.run(true)
		print("%d scenarios built%s, %d ms after the start" % [scenarios.size(), "" if ok else " (refused)", Time.get_ticks_msec()])
		var wrong := build.diagnostics.filter(func(d: Dictionary) -> bool: return d.severity == "error")
		if ok:
			for one: Dictionary in scenarios:
				said[one.name] = {"warned": _of(one, build.diagnostics)}
			break
		var left := []
		for one: Dictionary in scenarios:
			var its := _of(one, wrong)
			if its.is_empty():
				left.append(one)
			else:
				var coded := its.any(func(e: Dictionary) -> bool: return e.code != "")
				said[one.name] = {"refused": its} if coded else {"broken": its[0].message}   # purrc's own error
				DirAccess.remove_absolute(ProjectSettings.globalize_path(one.scene))
		var scripts := 0
		for d: Dictionary in wrong:   # No scene has it now, and it'd be refused again
			if (d.file as String).begins_with("res://scripts/"):
				scripts += 1
				DirAccess.remove_absolute(ProjectSettings.globalize_path(d.file))
		if left.size() == scenarios.size() and scripts == 0:
			printerr("FAIL: the build failed, of no scenario:\n%s\n%s" % ["\n".join(wrong.map(func(d: Dictionary) -> String: return "%s:%d %s: %s" % [d.file, d.line, d.code, d.message])), build.output])
			quit(1)
			return
		scenarios = left
	if scenarios.is_empty():
		Record.write(args[1], said)
		quit(0)
		return
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	process_frame.connect(_frame)


# What the build said of a scenario: of its scene, or of a script that its scene has
func _of(one: Dictionary, diagnostics: Array) -> Array:
	var its := []
	var scripts: PackedStringArray = []
	for path in ResourceLoader.get_dependencies(one.scene):
		scripts.append(path.get_slice("::", path.get_slice_count("::") - 1))
	for d: Dictionary in diagnostics:
		if d.file == one.scene or d.file in scripts:
			its.append({"code": d.code, "message": d.message})
	return its


# The game's main scene: a node with a command that changes to each scenario's
func _stage() -> void:
	var lines := PackedStringArray(["class_name Stage", "extends SimulatedIdentity" + ("2D" if _flat() else ""), "", "",
		"#@command @sender", "func go(_sender: int, number: int) -> void:"])
	for i in scenarios.size():
		lines.append("\tif number == %d:\n\t\tget_tree().change_scene_to_file(\"%s\")" % [i, scenarios[i].scene])
	var f := FileAccess.open(STAGE, FileAccess.WRITE)
	f.store_string("\n".join(lines) + "\n")
	f.close()


func _flat() -> bool:
	return ProjectSettings.get_setting("application/config/folder") == "2d"


func _frame() -> void:
	runner = root.get_node_or_null("Purr") as PurrRunner
	if runner == null or runner.simulation == null and runner.error == "" or current_scene == null:
		return
	if runner.error != "":
		printerr("FAIL: the game doesn't start: " + runner.error)
		quit(1)
		return
	if at < 0 or ticks == scenarios[at].ticks:
		_next()
		return
	var now := runner.packet.tick if runner.packet != null else -1
	if last < 0 and current_scene.scene_file_path != scenarios[at].scene:
		if Time.get_ticks_msec() - began > LONG_MS:
			_broken("the match never came to the scene")
		elif asked:
			_step()
		elif current_scene.scene_file_path == "res://stage.tscn" and current_scene.alive:
			runner.set_time_travel(1.0)   # What pausing needs. As a match's first tick is kept
			if runner.pause():
				asked = Simulated.send_command(current_scene.go, [at])
				_step()
		return
	if now != last:
		if last >= 0:   # The first that has the scene is before any tick of it
			ticks += 1
			Record.tick(current_scene, scenarios[at], trace)
		last = now
	_step()


func _step() -> void:
	if not runner.step():
		_broken("the match can't be stepped")


func _broken(why: String) -> void:
	said[scenarios[at].name] = {"broken": why}
	ticks = scenarios[at].ticks


func _next() -> void:
	if at >= 0 and not said[scenarios[at].name].has("broken"):
		said[scenarios[at].name].trace = trace
	at += 1
	if at == scenarios.size():
		print("all played, %d ms after the start" % Time.get_ticks_msec())
		Record.write(OS.get_cmdline_user_args()[1], said)
		quit(0)
		process_frame.disconnect(_frame)
		return
	trace = Record.start(scenarios[at])
	ticks = 0
	last = -1
	asked = false
	began = Time.get_ticks_msec()
	Session.start()
