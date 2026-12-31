## The debugger's Time Travel tab, the game's side (purr_travel.gd): what the tab says is done to the live match, and
## what it's told back is the match's. Nothing is kept until the tab says so; then pause, show, step, save, replay,
## continue and resume, each as the tab's button sends it.
extends SceneTree

const SAVED := "user://travel_debug.purrrec"

var phase := 0
var at := 0
var shown := 0
var hash := ""
var travel: PurrTravel
var told := {}   # the last state sent to the tab
var said := 0


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if Time.get_ticks_msec() > 90000:
		return _finish("FAIL: timed out at phase %d, tick %d, told %s" % [phase, tick, told])
	if runner and runner.error != "":
		return _finish("FAIL: " + runner.error)
	if runner == null or tick < 5:
		return false
	match phase:
		0:
			if int(runner.travel().get("state", -1)) != PurrTravel.State.OFF:
				return _finish("FAIL: ticks are kept before the tab asked: %s" % runner.travel())
			travel = PurrTravel.new()
			travel.tell = func(state: Dictionary) -> void: told = state
			travel.follow(runner)
			_say("keep", [10.0])
			at = tick
			phase = 1
		1:
			if tick < at + 40 or int(told.get("last", 0)) < at + 30:
				return false
			_say("pause")
			phase = 2
		2:
			if not told.get("paused", false):
				return false
			# A drag sends many ticks between two frames: the last is the one shown, and Godot can hand it over first
			shown = int(told.last) - 10
			said += 3
			travel.heard.hear("show", [shown, said])
			travel.heard.hear("show", [shown + 3, said - 1])
			travel.heard.hear("show", [shown - 5, said - 2])
			phase = 3
		3:
			if int(told.shown) != shown:
				return false
			hash = told.hash
			_say("step")
			phase = 4
		4:
			if int(told.shown) != shown + 1:
				return false
			_say("save", [ProjectSettings.globalize_path(SAVED)])
			if FileAccess.get_file_as_bytes(SAVED).size() < 32:
				return _finish("FAIL: save wrote no recording")
			_say("open", [ProjectSettings.globalize_path(SAVED)])
			_say("show", [shown])
			phase = 5
		5:
			if not told.get("replaying", false) or int(told.shown) != shown:
				return false
			if told.hash != hash or int(told.differs) != 0:
				return _finish("FAIL: the recording's tick %d is %s, the match's was %s" % [shown, told.hash, hash])
			_say("open", [ProjectSettings.globalize_path("user://no_such.purrrec")])
			if not String(travel.problem).contains("no_such.purrrec"):
				return _finish("FAIL: a missing recording should be named, not '%s'" % travel.problem)
			_say("end")
			_say("show", [shown])
			phase = 6
		6:
			if told.get("replaying", true) or int(told.shown) != shown:
				return false
			_say("continue")
			phase = 7
		7:
			if told.get("paused", true):
				return false
			if int(told.last) > shown + 60:
				return _finish("FAIL: the match went on from %d, not from %d" % [told.last, shown])
			print("--- time travel tab: kept, paused, showed %d, stepped, saved, replayed exactly, went on from it" % shown)
			_say("keep", [0.0])
			return _finish("")
	return false


# What a button of the tab says, done at once
func _say(what: String, data := []) -> void:
	said += 1
	travel.heard.hear(what, data + [said])
	travel._process(0.0)


func _finish(failure: String) -> bool:
	if failure != "":
		printerr(failure)
	quit(1 if failure != "" else 0)
	return true
