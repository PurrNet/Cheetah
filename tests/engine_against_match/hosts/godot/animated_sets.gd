## The scenarios of what animations set of the match beside bones, the same in 2D and in 3D: a shape's `disabled`, place and
## size, an area's `monitoring`, and the fields of simulated scripts. `on` is the file of cases that asks for them. Its
## Dancer (scripts/dancer_holds.gd) has the fields, and under it the body Hit, whose Shape0 a ray looks at from above, and the
## area Zone, which a body stands in
extends RefCounted

const ONCE := Animation.LOOP_NONE
const ROUND := Animation.LOOP_LINEAR
const TO_AND_FRO := Animation.LOOP_PINGPONG
const AUTO := {"advance_mode": AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO}
const STEPS := {"update": Animation.UPDATE_DISCRETE}

var on: RefCounted
var flat := false
var tree: AnimationTree


func cases(from: RefCounted) -> void:
	on = from
	flat = on.folder == "2d"
	_left()
	_kinds()
	_blends()


# No key is at a tick's own time, which rounding would decide
func _scenario(name: String, seconds: float, says: String) -> void:
	on.scenario("anim_sets_" + name, seconds, says, {"flag": {"ticks": 2}, "count": {"ticks": 2}, "number": {"ticks": 2, "within": 0.02},
		"place": {"ticks": 2, "within": 2.0 if flat else 0.02}})
	on.after(0.05)


# A track of a clip: what `path` is at each second
func _track(clip: Animation, path: String, keys: Dictionary, how := {}) -> Animation:
	var track := clip.add_track(how.get("type", Animation.TYPE_VALUE))
	clip.track_set_path(track, NodePath(path))
	for at: float in keys:
		if how.get("type", Animation.TYPE_VALUE) == Animation.TYPE_BEZIER:
			clip.bezier_track_insert_key(track, at, keys[at], how.get("in", Vector2.ZERO), how.get("out", Vector2.ZERO))
		else:
			clip.track_insert_key(track, at, keys[at], how.get("transition", 1.0))
	if how.get("type", Animation.TYPE_VALUE) == Animation.TYPE_VALUE:
		clip.value_track_set_update_mode(track, how.get("update", Animation.UPDATE_CONTINUOUS))
		clip.track_set_interpolation_type(track, how.get("interpolation", Animation.INTERPOLATION_LINEAR))
	return clip


func _clip(length: float, loop := ROUND) -> Animation:
	return on.slide(length, loop, 0, 1)


func _size(x: float, y: float) -> Variant:
	return Vector2(x, y) * 100.0 if flat else Vector3(x, y, 1)


# A place `up` over where the thing would be
func _up(up: float) -> Variant:
	return Vector2(0, -up * 100.0) if flat else Vector3(0, up, 0)


# The dancer with these clips and the script `file`, and what its clips set watched
func _dancer(clips: Dictionary, machine: AnimationNodeStateMachine, file: String, says := {}) -> Node:
	var node: Node = on.dancer(clips, machine, file, {}, says.get("animator", {}))
	tree = node.get_node("AnimationTree")
	tree.deterministic = says.get("deterministic", false)
	tree.callback_mode_discrete = says.get("discrete", AnimationMixer.ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS)
	if says.has("reset"):
		(node.get_node("AnimationPlayer") as AnimationPlayer).get_animation_library("").add_animation("RESET", says.reset)
	var hit: Node
	var zone: Node
	if flat:
		hit = on.body(AnimatableBody2D.new(), "Hit", on.box(Vector2(100, 100)), Vector2(300, 0), 0.0, node)
		zone = on.script(on.body(Area2D.new(), "Zone", on.box(Vector2(100, 100)), Vector2(600, 0), 0.0, node), "sensor")
		on.body(AnimatableBody2D.new(), "Stands", on.ball(20), Vector2(600, 0))
	else:
		hit = on.body(AnimatableBody3D.new(), "Hit", on.box(Vector3.ONE), Vector3(3, 0, 0), Vector3.ZERO, node)
		zone = on.script(on.body(Area3D.new(), "Zone", on.box(Vector3.ONE), Vector3(6, 0, 0), Vector3.ZERO, node), "sensor")
		on.body(AnimatableBody3D.new(), "Stands", on.ball(0.2), Vector3(6, 0, 0))
	var eye: Node = on.add(Node2D.new() if flat else Node3D.new(), "Eye")
	eye.set("position", Vector2(300, -400) if flat else Vector3(3, 4, 0))
	on.watch(on.script(eye, "seer", {"how": "all", "to": Vector2(0, 500) if flat else Vector3(0, -5, 0)}), "hit at", "place")
	on.made.back().watch["Eye hit"] = "flag"
	on.watch(hit.get_node("Shape0"), "disabled")
	on.watch(zone, "came went")
	on.watch(node, "power combo blocking stance")
	on.watch(node, "aim tint", "place")
	return node


func _two(goes := {}) -> AnimationNodeStateMachine:
	return on.machine({"First": "First", "Second": "Second"}, [["Start", "First"], ["First", "Second", AUTO.merged({"advance_condition": "go"}).merged(goes)],
		["Second", "First", AUTO.merged({"advance_condition": "stay"}).merged(goes)]])


# One clip that sets each thing, and another that sets some of them
func _both() -> Dictionary:
	var first := _clip(0.97)
	_track(first, "Hit/Shape0:disabled", {0.0: true, 0.243: false, 0.611: true}, STEPS)
	_track(first, "Hit/Shape0:position", {0.0: _up(0), 0.97: _up(0.5)})
	_track(first, "Zone:monitoring", {0.0: true, 0.409: false, 0.707: true}, STEPS)
	_track(first, ".:power", {0.0: 2.0, 0.97: 3.0})
	_track(first, ".:combo", {0.0: 1, 0.258: 4, 0.543: 2}, STEPS)
	_track(first, ".:stance", {0.0: 0, 0.442: 2}, STEPS)
	var second := _clip(0.83)
	_track(second, "Hit/Shape0:disabled", {0.0: false, 0.309: true}, STEPS)
	_track(second, "Hit/Shape0:shape:size", {0.0: _size(1, 1), 0.83: _size(1, 1.6)})
	_track(second, ".:combo", {0.0: 5, 0.442: 6}, STEPS)
	_track(second, ".:blocking", {0.0: false, 0.174: true, 0.626: false}, STEPS)
	_track(second, ".:aim", {0.0: Vector2(1, 2) if flat else Vector3(1, 2, 2), 0.83: Vector2(1.5, 2.5) if flat else Vector3(1.5, 2.5, 2.5)})
	_track(second, ".:tint", {0.0: Color(0, 0, 0), 0.83: Color(0.5, 0.4, 0.25)})
	return {"First": first, "Second": second}


# What a state's clip doesn't set, as it's left and while the next comes in
func _left() -> void:
	for fade: Array in [["cut", 0.0, "a cut"], ["fade", 0.47, "an Xfade Time of 0.47 s"]]:
		for how: Array in [["", false, false, ""], ["_reset", false, true, ", and a RESET animation"], ["_deterministic", true, false, ", the tree Deterministic"],
				["_deterministic_reset", true, true, ", the tree Deterministic and a RESET animation"]]:
			_scenario(fade[0] + how[0], 2.6, "Two states whose clips set a hitbox, an area and fields, each some of them, with %s between them%s." % [fade[2], how[3]])
			var says := {"deterministic": how[1]}
			if how[2]:
				var reset := Animation.new()
				_track(reset, "Hit/Shape0:disabled", {0.0: true}, STEPS)
				_track(reset, "Hit/Shape0:shape:size", {0.0: _size(1, 2)})
				_track(reset, ".:combo", {0.0: 3}, STEPS)
				_track(reset, ".:power", {0.0: 1.5})
				_track(reset, ".:aim", {0.0: Vector2(1, 2) if flat else Vector3(1, 2, 3)})
				says["reset"] = reset
			_dancer(_both(), _two({"xfade_time": fade[1]}), "dancer_holds_goes", says)


func _one(clip: Animation, settings := {}, says := {}) -> void:
	_dancer({"First": clip}, on.machine({"First": on.plays("First", settings)}, [["Start", "First"]]), "dancer_holds", says)


# The ways of a clip and of its tracks
func _kinds() -> void:
	for loop: Array in [["once", ONCE], ["round", ROUND], ["pingpong", TO_AND_FRO]]:
		for way: Array in [["", {}], ["_backward", {"play_mode": AnimationNodeAnimation.PLAY_MODE_BACKWARD}]]:
			_scenario(loop[0] + way[0], 2.6, "A clip whose Loop Mode is %s%s." % [loop[0], ", played backward" if way[0] else ""])
			var clip: Animation = _both().First
			clip.loop_mode = loop[1]
			_one(clip, way[1])
	_scenario("continuous", 2.6, "Tracks of a bool and of whole numbers whose Update Mode is Continuous.")
	var clip := _clip(0.97)
	_track(clip, "Hit/Shape0:disabled", {0.0: true, 0.243: false, 0.611: true})
	_track(clip, ".:combo", {0.0: 1, 0.543: 6})
	_track(clip, ".:blocking", {0.0: false, 0.5: true})
	_one(clip)
	_scenario("capture", 2.6, "Tracks whose Update Mode is Capture.")
	clip = _clip(0.97)
	_track(clip, "Hit/Shape0:shape:size", {0.2: _size(1, 1), 0.7: _size(1, 3)}, {"update": Animation.UPDATE_CAPTURE})
	_track(clip, ".:power", {0.243: 4.0, 0.611: 8.0}, {"update": Animation.UPDATE_CAPTURE})
	_one(clip)
	for way: Array in [["nearest", {"interpolation": Animation.INTERPOLATION_NEAREST}], ["cubic", {"interpolation": Animation.INTERPOLATION_CUBIC}], ["eased", {"transition": 3.0}],
			["bezier", {"type": Animation.TYPE_BEZIER, "in": Vector2(-0.2, 0), "out": Vector2(0.2, 1)}]]:
		_scenario(way[0], 2.6, "Tracks whose keys go %s." % way[0])
		clip = _clip(0.97)
		_track(clip, ".:power", {0.0: 1.0, 0.243: 4.0, 0.611: 2.0}, way[1])
		_track(clip, "Hit/Shape0:position:y", {0.0: 0.0, 0.5: (-100.0 if flat else 1.0)}, way[1])
		_track(clip, "Hit/Shape0:shape:size:y", {0.0: (100.0 if flat else 1.0), 0.611: (200.0 if flat else 2.0)}, way[1])
		_one(clip)
	if not flat:
		_scenario("position_track", 2.6, "A 3D Position track of a shape.")
		clip = _clip(0.97)
		var track := clip.add_track(Animation.TYPE_POSITION_3D)
		clip.track_set_path(track, ^"Hit/Shape0")
		clip.position_track_insert_key(track, 0.0, Vector3.ZERO)
		clip.position_track_insert_key(track, 0.5, Vector3(0, 1, 0))
		_one(clip)
	for mode: Array in [["dominant", AnimationMixer.ANIMATION_CALLBACK_MODE_DISCRETE_DOMINANT], ["recessive", AnimationMixer.ANIMATION_CALLBACK_MODE_DISCRETE_RECESSIVE]]:
		for fade: Array in [["", 0.0], ["_fade", 0.47]]:
			_scenario(mode[0] + fade[0], 2.6, "Two states that set values key by key, as the tree's Callback Mode Discrete is %s%s." % [mode[0], " and the Xfade Time 0.47 s" if fade[0] else ""])
			_dancer(_both(), _two({"xfade_time": fade[1]}), "dancer_holds_goes", {"discrete": mode[1]})


# Two clips at once
func _blends() -> void:
	for deterministic in [false, true]:
		_scenario("blend" + ("_deterministic" if deterministic else ""), 2.6, "A BlendSpace1D of two clips that set some of the same%s." % (", the tree Deterministic" if deterministic else ""))
		var line := AnimationNodeBlendSpace1D.new()
		line.add_blend_point(on.plays("First"), 0.0)
		line.add_blend_point(on.plays("Second"), 1.0)
		_dancer(_both(), on.machine({"Move": line}, [["Start", "Move"]]), "dancer_holds_mixes", {"deterministic": deterministic, "animator": {"blend_parameters": {"Move": "speed"}}})
	_scenario("angle", 2.6, "A track whose interpolation is Linear Angle, over the turn's end, through a fade.")
	var clips := {"First": _clip(0.97), "Second": _clip(0.83)}
	_track(clips.First, ".:power", {0.0: 6.0, 0.5: 0.2}, {"interpolation": Animation.INTERPOLATION_LINEAR_ANGLE})
	_track(clips.Second, ".:power", {0.0: 0.1, 0.5: 5.9}, {"interpolation": Animation.INTERPOLATION_LINEAR_ANGLE})
	_dancer(clips, _two({"xfade_time": 0.61}), "dancer_holds_goes")
