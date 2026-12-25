## What the web's reader takes of a frame that shows a crowd (crowd.gd), beside what the extension does: all of it coming,
## standing, walking and one in a hundred walking. Printed, and held to no number; every frame of it is the same by both
## (both_readers.gd).
##   godot --headless --path <project> --script res://tests/members/pages.gd -- [frames of each] [count]
extends "res://tests/both_readers.gd"

const SCENES := [["standing", 0], ["walking", 1], ["one in a hundred walking", 100]]

var count := 1000
var crowd := ""     # The Crowd's "birth:lineage"
var scene := -1     # Of SCENES, -1 until all have come
var since := 0      # The frame its order was sent in
var over := false


func _initialize() -> void:
	super()
	if OS.get_cmdline_user_args().size() > 1:
		count = int(OS.get_cmdline_user_args()[1])


func _checked() -> bool:
	if crowd == "":
		for key: String in here.fields:
			if here.fields[key].has("Crowd.made"):
				crowd = key
		@warning_ignore("integer_division")
		if crowd == "" or shown <= frames / 2: # When what's read is what a game reads (_same_wants)
			crowd = ""
			return true
		took = [PackedInt64Array(), PackedInt64Array()]
		return _tell("Crowd_fill", [count, false, false])
	if scene < 0:
		if here.nodes.size() <= count:
			took = [PackedInt64Array(), PackedInt64Array()] # The next may be the one they come in
			return true
		_say_times("%d nodes that come" % count)
	elif shown == since + 10:
		took = [PackedInt64Array(), PackedInt64Array()] # The order is in every node
		return true
	elif shown < since + 10 + frames:
		return true
	else:
		_say_times("%d nodes %s" % [count, SCENES[scene][0]])
	scene += 1
	since = shown
	over = scene == SCENES.size()
	return over or _tell("Crowd_order", [SCENES[scene][1], 0, 0, false])


func _tell(command: String, values: Array) -> bool:
	var ids := crowd.split(":")
	return runner.simulation.send_command(command, int(ids[0]), int(ids[1]), values) or not fail(runner.simulation.last_error())


func _ended() -> bool:
	return over
