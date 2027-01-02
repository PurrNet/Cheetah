## The scenarios of animation, the same in 2D and in 3D: `on` is the file of cases that asks for them, whose dancer() is a
## rig with an AnimationTree, and whose clips move its part along x
extends RefCounted

const ONCE := Animation.LOOP_NONE
const ROUND := Animation.LOOP_LINEAR
const TO_AND_FRO := Animation.LOOP_PINGPONG
const AUTO := {"advance_mode": AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO}
const AT_END := {"advance_mode": AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO, "switch_mode": AnimationNodeStateMachineTransition.SWITCH_MODE_AT_END}
const SYNC := {"advance_mode": AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO, "switch_mode": AnimationNodeStateMachineTransition.SWITCH_MODE_SYNC}

var on: RefCounted


func cases(from: RefCounted) -> void:
	on = from
	_clips()
	_transitions()
	_blends()


# In a scene's first tick Godot shows a clip at its start, and the match a tick into it. As a clip loops Godot shows its
# end, and the match its start
func _scenario(name: String, seconds: float, says: String, loops := 1.0) -> void:
	on.scenario("anim_" + name, seconds, says, {"place": {"ticks": 2, "within": on.LOOPS.within * loops}, "turn": {"ticks": 2}, "size": {"ticks": 2}})
	on.after(0.05)


# One state that plays `clip` as `settings` say
func _state(clip: Animation, settings := {}) -> void:
	on.dancer({"Move": clip}, on.machine({"Move": on.plays("Move", settings)}, [["Start", "Move"]]))


func _clips() -> void:
	for loop: Array in [["once", ONCE, "None"], ["round", ROUND, "Linear"], ["pingpong", TO_AND_FRO, "Ping-Pong"]]:
		_scenario("%s" % loop[0], 2.6, "A clip of a second whose Loop Mode is %s." % loop[2])
		_state(on.slide(1.0, loop[1], 0, 1))
		_scenario("%s_backward" % loop[0], 2.6, "A state whose Play Mode is Backward, its clip's Loop Mode %s." % loop[2])
		_state(on.slide(1.0, loop[1], 0, 1), {"play_mode": AnimationNodeAnimation.PLAY_MODE_BACKWARD})
		_scenario("%s_start_offset" % loop[0], 2.6, "A state with a Custom Timeline: a Start Offset of half a second, its clip's Loop Mode %s." % loop[2])
		_state(on.slide(1.0, loop[1], 0, 1), {"use_custom_timeline": true, "timeline_length": 1.0, "start_offset": 0.5, "loop_mode": loop[1]})
	_scenario("timeline_stretched", 2.6, "A state with a Custom Timeline of 2 seconds that stretches its clip of one.")
	_state(on.slide(1.0, ROUND, 0, 1), {"use_custom_timeline": true, "timeline_length": 2.0, "stretch_time_scale": true, "loop_mode": ROUND})
	_scenario("track_off", 1.5, "A clip whose track is switched off.")
	var off: Animation = on.slide(1.0, ROUND, 0, 1)
	off.track_set_enabled(0, false)
	_state(off)
	_scenario("one_track_off", 1.5, "A clip that moves two parts, the track of the second switched off.")
	off = on.slide(1.0, ROUND, 0, 1)
	off.track_set_enabled(on.slide_too(off, {0.0: 0.0, 1.0: 1.0}, true), false)
	_state(off)
	on.watch_tip("place")
	_scenario("keys_inside", 2.6, "A clip whose keys are from 0.3 s to 0.7 s of its second.")
	_state(on.keyed(1.0, ROUND, {0.3: 0.2, 0.5: 1.0, 0.7: 0.4}))
	for way: Array in [["nearest", Animation.INTERPOLATION_NEAREST], ["cubic", Animation.INTERPOLATION_CUBIC]]:
		_scenario("%s" % way[0], 1.5, "A clip whose track's interpolation is %s." % (way[0] as String).capitalize())
		_state(on.keyed(1.0, ONCE, {0.0: 0.0, 0.25: 1.0, 0.5: 0.2, 1.0: 0.8}, false, way[1]))
	_scenario("loop_wrap", 2.6, "A looping clip whose last key is before its end, with the track's Loop Wrap on.")
	_state(on.keyed(1.0, ROUND, {0.0: 0.0, 0.6: 1.0}))
	_scenario("loop_wrap_off", 2.6, "The same with Loop Wrap off.")
	var clamped: Animation = on.keyed(1.0, ROUND, {0.0: 0.0, 0.6: 1.0})
	clamped.track_set_interpolation_loop_wrap(0, false)
	_state(clamped)
	_scenario("turns_and_grows", 1.5, "A clip that turns a part by 170 degrees and doubles its height.")
	var turning: Animation = on.slide(1.0, ONCE, 0, 1)
	on.turn_too(turning, [[0.0, 0.0, 1.0], [0.5, 90.0, 1.5], [1.0, 170.0, 2.0]])
	_state(turning)
	on.watch_tip("turn size")


# Two states, First and Second, whose clips are apart: which one plays, how far along, and how much of each is seen
func _two(name: String, says: String, goes: Dictionary, file := "dancer", values := {}, first := ONCE, seconds := 2.0) -> void:
	_scenario(name, seconds, says)
	on.dancer({"First": on.slide(0.5, first, 0, 1), "Second": on.slide(1.0, ONCE, 3, 5)},
		on.machine({"First": "First", "Second": "Second"}, [["Start", "First"], ["First", "Second", goes]]), file, values)


func _transitions() -> void:
	const FADE := {"xfade_time": 0.3}
	_two("at_end", "A transition whose Switch Mode is At End, after a clip of half a second.", AT_END)
	_two("at_end_fade", "The same with an Xfade Time of 0.3 s.", AT_END.merged(FADE))
	_two("at_once", "A transition whose Advance Mode is Auto, with no condition, its Switch Mode Immediate.", AUTO)
	_two("at_once_fade", "The same with an Xfade Time of 0.3 s.", AUTO.merged(FADE))
	_two("at_end_of_a_loop", "A transition At End from a clip that loops.", AT_END, "dancer", {}, ROUND)
	_two("at_end_of_a_loop_break", "The same with Break Loop At End on.", AT_END.merged({"break_loop_at_end": true}), "dancer", {}, ROUND)
	for fade: Array in [["", {}], ["_fade", FADE]]:
		_two("condition" + fade[0], "A transition with an Advance Condition that a script sets after 0.7 s%s." % ("" if fade[1].is_empty() else ", with an Xfade Time of 0.3 s"),
			AUTO.merged({"advance_condition": "go"}).merged(fade[1]), "dancer_goes", {"at": 42}, ONCE if fade[0] else ROUND)
		_two("expression" + fade[0], "A transition with the Advance Expression `speed > 0.41`, true after 0.4 s.",
			AUTO.merged({"advance_expression": "speed > 0.41"}).merged(fade[1]), "dancer_speeds", {"rate": 1.0}, ONCE if fade[0] else ROUND)
		_two("sync" + fade[0], "A transition whose Switch Mode is Sync, by a condition after 0.7 s.",
			SYNC.merged({"advance_condition": "go"}).merged(fade[1]), "dancer_goes", {"at": 42}, ONCE if fade[0] else ROUND)
		_two("condition_at_end" + fade[0], "A transition At End that also has an Advance Condition, true after 0.7 s.",
			AT_END.merged({"advance_condition": "go"}).merged(fade[1]), "dancer_goes", {"at": 42}, ONCE if fade[0] else ROUND)
	_two("expression_and", "A transition with the Advance Expression `speed > 0.3 and speed < 5.0`.",
		AUTO.merged({"advance_expression": "speed > 0.3 and speed < 5.0"}), "dancer_speeds", {"rate": 1.0}, ROUND)
	_two("no_reset", "A transition whose Reset is off.", AUTO.merged({"advance_condition": "go", "reset": false}), "dancer_goes", {"at": 42}, ROUND)
	_two("disabled", "A transition whose Advance Mode is Disabled.", {"advance_mode": AnimationNodeStateMachineTransition.ADVANCE_MODE_DISABLED})
	_two("enabled_condition", "A transition whose Advance Mode is Enabled, which only travel() takes, with a condition that a script sets.", {"advance_condition": "go"}, "dancer_goes", {"at": 42}, ROUND)
	_two("enabled_only", "A transition whose Advance Mode is Enabled, which only travel() takes, with no condition.", {})
	var curve := Curve.new()
	curve.add_point(Vector2(0, 0), 0, 0)
	curve.add_point(Vector2(1, 1), 4, 4)
	_two("fade_curve", "A transition with an Xfade Time of 0.5 s and an Xfade Curve that is slow at first.", AUTO.merged({"advance_condition": "go", "xfade_time": 0.5, "xfade_curve": curve}), "dancer_goes", {"at": 30}, ROUND)
	_scenario("play", 2.0, "A script that plays a state no transition goes to, after half a second.")
	on.dancer({"First": on.slide(0.5, ROUND, 0, 1), "Second": on.slide(1.0, ONCE, 3, 5)}, on.machine({"First": "First", "Second": "Second"}, [["Start", "First"]]), "dancer_plays", {"at": 30})
	_scenario("combo", 2.5, "Three clips of half a second, one At End after the other with fades of 0.1 s, and back to the first.")
	on.dancer({"A": on.slide(0.5, ONCE, 0, 1), "B": on.slide(0.5, ONCE, 2, 3), "C": on.slide(0.5, ONCE, 4, 5)}, on.machine({"A": "A", "B": "B", "C": "C"},
		[["Start", "A"], ["A", "B", AT_END.merged({"xfade_time": 0.1})], ["B", "C", AT_END.merged({"xfade_time": 0.1})], ["C", "A", AT_END.merged({"xfade_time": 0.1})]]))
	_scenario("priority", 1.5, "Two transitions that are true at once: the one with the lower Priority is taken.")
	on.dancer({"First": on.slide(0.5, ROUND, 0, 1), "Second": on.slide(1.0, ONCE, 3, 5), "Third": on.slide(1.0, ONCE, 7, 9)}, on.machine({"First": "First", "Second": "Second", "Third": "Third"},
		[["Start", "First"], ["First", "Second", AUTO.merged({"advance_condition": "go", "priority": 2})], ["First", "Third", AUTO.merged({"advance_condition": "go", "priority": 1})]]), "dancer_goes", {"at": 30})
	_scenario("part_left", 2.0, "A clip that moves the root, and then one that moves the tip alone: where the root goes.")
	on.dancer({"First": on.slide(0.5, ONCE, 0.5, 1), "Second": on.slide(1.0, ONCE, 0, 1, true)}, on.machine({"First": "First", "Second": "Second"}, [["Start", "First"], ["First", "Second", AT_END]]))
	on.watch_tip("place")
	_scenario("part_left_kept", 2.0, "A clip that moves the root, and then one that moves the tip alone, in a tree whose Deterministic is off: where the root stays.")
	_kept({"First": on.slide(0.5, ONCE, 0.5, 1), "Second": on.slide(1.0, ONCE, 0, 1, true)}, AT_END)
	_scenario("parts_kept", 2.0, "Two clips that move the same bones, with a fade between them, in a tree whose Deterministic is off.")
	var both := {"First": on.slide(0.5, ONCE, 0.5, 1), "Second": on.slide(1.0, ONCE, 3, 5)}
	on.slide_too(both.First, {0.0: 0.0, 0.5: 1.0}, true)
	on.slide_too(both.Second, {0.0: 2.0, 1.0: 1.0}, true)
	_kept(both, AT_END.merged({"xfade_time": 0.3}))


# Two states in a tree that leaves a bone as it was where a clip doesn't move it
func _kept(clips: Dictionary, goes: Dictionary) -> void:
	var node: Node = on.dancer(clips, on.machine({"First": "First", "Second": "Second"}, [["Start", "First"], ["First", "Second", goes]]))
	(node.get_node("AnimationTree") as AnimationTree).deterministic = false
	on.watch_tip("place")


func _blends() -> void:
	for blend: Array in [["interpolated", AnimationNodeBlendSpace1D.BLEND_MODE_INTERPOLATED], ["discrete", AnimationNodeBlendSpace1D.BLEND_MODE_DISCRETE], ["carry", AnimationNodeBlendSpace1D.BLEND_MODE_DISCRETE_CARRY]]:
		_scenario("blend_1d_%s" % blend[0], 2.0, "A BlendSpace1D of three clips, its Blend Mode %s, by a parameter that goes from 0 to 1." % (blend[0] as String).capitalize(), 2.0 if blend[0] == "interpolated" else 1.0)
		var line := AnimationNodeBlendSpace1D.new()
		line.blend_mode = blend[1]
		for point: Array in [["Idle", 0.0], ["Walk", 0.4], ["Run", 1.0]]:
			line.add_blend_point(on.plays(point[0]), point[1])
		on.dancer({"Idle": on.slide(1.0, ROUND, 0, 0), "Walk": on.slide(1.0, ROUND, 1, 2), "Run": on.slide(1.0, ROUND, 4, 6)}, on.machine({"Move": line}, [["Start", "Move"]]),
			"dancer_speeds", {"rate": 0.5}, {"blend_parameters": {"Move": "speed"}})
	_scenario("blend_1d_sync", 2.0, "The same Interpolated, with Sync on.", 2.0)
	var synced := AnimationNodeBlendSpace1D.new()
	synced.sync = true
	for point: Array in [["Idle", 0.0], ["Walk", 0.4], ["Run", 1.0]]:
		synced.add_blend_point(on.plays(point[0]), point[1])
	on.dancer({"Idle": on.slide(1.0, ROUND, 0, 0), "Walk": on.slide(1.0, ROUND, 1, 2), "Run": on.slide(1.0, ROUND, 4, 6)}, on.machine({"Move": synced}, [["Start", "Move"]]),
		"dancer_speeds", {"rate": 0.5}, {"blend_parameters": {"Move": "speed"}})
	_scenario("blend_1d_lengths", 2.0, "A BlendSpace1D of a clip of a second and one of half a second, each a bit off so that no loop ends on a tick.")
	var two := AnimationNodeBlendSpace1D.new()
	two.add_blend_point(on.plays("Walk"), 0.0)
	two.add_blend_point(on.plays("Run"), 1.0)
	on.dancer({"Walk": on.slide(0.97, ROUND, 0, 1), "Run": on.slide(0.52, ROUND, 0, 2)}, on.machine({"Move": two}, [["Start", "Move"]]), "dancer_speeds", {"rate": 0.5}, {"blend_parameters": {"Move": "speed"}})
	if "sync_mode" in two:   # (from Godot 4.7 on)
		_scenario("blend_1d_lengths_in_step", 2.0, "The same with its Sync Mode at Cyclic Mutable.")
		two = two.duplicate()
		two.set("sync_mode", 2)
		on.dancer({"Walk": on.slide(1.0, ROUND, 0, 1), "Run": on.slide(0.5, ROUND, 0, 2)}, on.machine({"Move": two}, [["Start", "Move"]]), "dancer_speeds", {"rate": 0.5}, {"blend_parameters": {"Move": "speed"}})
	_scenario("blend_2d", 2.0, "A BlendSpace2D of four clips by two parameters.")
	var plane := AnimationNodeBlendSpace2D.new()
	for point: Array in [["A", Vector2(0, 0)], ["B", Vector2(1, 0)], ["C", Vector2(0, 1)], ["D", Vector2(1, 1)]]:
		plane.add_blend_point(on.plays(point[0]), point[1])
	on.dancer({"A": on.slide(1.0, ROUND, 0, 0), "B": on.slide(1.0, ROUND, 1, 2), "C": on.slide(1.0, ROUND, 4, 5), "D": on.slide(1.0, ROUND, 8, 8)}, on.machine({"Move": plane}, [["Start", "Move"]]),
		"dancer_strafes", {"rate": 0.5}, {"blend_parameters": {"Move": "speed,side"}})
	_scenario("one_tree_of_two", 1.5, "Two of one name whose AnimationTrees share a state machine, each with a clip of its own by the name it plays.")
	var shared: AnimationNodeStateMachine = on.machine({"Move": "Move"}, [["Start", "Move"]])
	on.dancer({"Move": on.slide(1.0, ROUND, 0, 1, true)}, shared, "dancer", {}, {}, on.add(ClassDB.instantiate(on.root.get_class()), "Left"))
	on.watch_tip("place", "Left/Dancer")
	on.dancer({"Move": on.slide(1.0, ROUND, 2, 4)}, shared)
	_scenario("no_state_machine", 1.0, "An AnimationTree whose root is a blend tree.")
	var tree := AnimationNodeBlendTree.new()
	tree.add_node("Move", on.plays("Move"))
	tree.connect_node("output", 0, "Move")
	on.dancer({"Move": on.slide(1.0, ROUND, 0, 1)}, tree)
