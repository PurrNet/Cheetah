## What Godot's bake takes of an AnimationTree and what it refuses (PurrBuildAnimator), read by the purr the PURR variable
## names: a clip's last pose at its end whatever its length, advance expressions, 2D blend spaces, priorities, and an error
## for each part the match would leave out without a word.
extends SceneTree

const LENGTH := 0.77   # not whole frames of a sixtieth
var failed := false


func check(good: bool, what: String) -> void:
	if not good:
		printerr("FAIL: " + what)
		failed = true


func animation(length: float) -> Animation:
	var a := Animation.new()
	a.length = length
	var t := a.add_track(Animation.TYPE_POSITION_3D)
	a.track_set_path(t, "Rig:Root")
	a.position_track_insert_key(t, 0.0, Vector3.ZERO)
	a.position_track_insert_key(t, length, Vector3(1, 2, 3))
	return a


func event(a: Animation, function: String, arguments: Array) -> void:
	var t := a.add_track(Animation.TYPE_METHOD)
	a.track_set_path(t, ".")
	a.track_insert_key(t, 0.25, {"method": StringName(function), "args": arguments})


func plays(name: String) -> AnimationNodeAnimation:
	var n := AnimationNodeAnimation.new()
	n.animation = name
	return n


# An object with a PurrAnimator, a one-bone skeleton and a state machine of the states
func object(states: Dictionary, animations: Dictionary, settings := {}, node: Node3D = Node3D.new()) -> Node3D:
	node.name = "Guard"
	var rig := Skeleton3D.new()
	rig.name = "Rig"
	rig.add_bone("Root")
	node.add_child(rig)
	var library := AnimationLibrary.new()
	for a: String in animations:
		library.add_animation(a, animations[a])
	var player := AnimationPlayer.new()
	player.name = "AnimationPlayer"
	player.add_animation_library("", library)
	node.add_child(player)
	var machine := AnimationNodeStateMachine.new()
	for s: String in states:
		machine.add_node(s, states[s])
	var tree := AnimationTree.new()
	tree.active = false
	tree.tree_root = machine
	node.add_child(tree)
	var animator := PurrAnimator.new()
	for s: String in settings:
		animator.set(s, settings[s])
	node.add_child(animator)
	return node


func connect_(node: Node3D, from: String, to: String, settings := {}) -> void:
	var t := AnimationNodeStateMachineTransition.new()
	for s: String in settings:
		t.set(s, settings[s])
	(node.get_child(2).tree_root as AnimationNodeStateMachine).add_transition(from, to, t)


# [purr's exit code, what it said] of the object's animator baked
func baked(d: Dictionary, uses := [], events := [], host := "godot", all := [d]) -> Array:
	var folder := "user://animator_bake"
	DirAccess.make_dir_recursive_absolute(folder)
	check(PurrBuildAnimator.write(all, folder, host, [{"controller": d.purr_name, "classes": ["Guard"]}], uses, events) == "", "the bake's files are written")
	var out := []
	var code := OS.execute(OS.get_environment("PURR"), ["bake", ProjectSettings.globalize_path(folder.path_join(PurrBuildAnimator.FILE))], out, true)
	return [code, "".join(out)]


func faults(node: Node3D, code: String, words: Array) -> void:
	var d := PurrBuildAnimator.describe(node)
	var said := str(d.get("faults", []))
	check(d.get("faults", []).size() == 1, "one fault with %s, and there were: %s" % [words, said])
	for w: String in [code] + words:
		check(w in said, "a fault that says `%s`, and it said: %s" % [w, said])
	node.free()


# Those of one name that share an AnimationTree have a controller each where they differ, and one where they don't
func one_tree_of_many() -> void:
	var space := AnimationNodeBlendSpace1D.new()
	space.callv("add_blend_point", [plays("walk"), 0.0, -1] + (["walk"] if Engine.get_version_info().hex >= 0x040700 else []))   # A name, from 4.7 on
	var first := object({"Move": space}, {"walk": animation(1.0)})
	var others := [object({}, {"walk": animation(1.0)}), object({}, {"walk": animation(2.0)}), object({}, {"walk": animation(1.0)}, {"blend_parameters": {"Move": "speed"}}), object({}, {"walk": animation(2.0)})]
	for it: Node3D in others:
		(it.get_child(2) as AnimationTree).tree_root = (first.get_child(2) as AnimationTree).tree_root
	var taken := {}
	var made := ([first] + others).map(func(it: Node3D) -> Dictionary: return PurrBuildAnimator.apart(PurrBuildAnimator.describe(it), taken))
	var names := made.map(func(d: Dictionary) -> String: return d.purr_name)
	var one: String = names[0]
	check(names == [one, one, one + "_2", one + "_3", one + "_2"], "a controller for each kind of them: %s" % [names])
	check(PurrBuildAnimator.component_expr(made[2]) == "Animator.Animated { controller = Animator.Controller.%s_2 }" % one, "each plays its own: " + PurrBuildAnimator.component_expr(made[2]))
	var got := baked(made[2], [], [], "godot", taken.values())
	check(got[0] == 0 and got[1].count("length = 2") == 1 and got[1].count("length = 1") == 2, "purr takes all three: " + got[1])
	for it: Node3D in [first] + others:
		it.free()


func line(nodes: Array, settings := {}) -> AnimationNodeBlendSpace1D:
	var space := AnimationNodeBlendSpace1D.new()
	for i in nodes.size():
		space.callv("add_blend_point", [nodes[i], float(i), -1] + ([str(i)] if Engine.get_version_info().hex >= 0x040700 else []))   # A name, from 4.7 on
	for s: String in settings:
		space.set(s, settings[s])
	return space


# How a blend space's animations go on in the match, by its settings. Nothing says so where they're always as far through as
# each other (tests/spaces/ plays them beside Godot's own)
func how_spaces_go() -> void:
	var old := not "sync_mode" in AnimationNodeBlendSpace1D.new()
	var reads := "First" if old else "Last"
	var none := {"sync": false} if old else {"sync_mode": 0}
	var on := {"sync": true} if old else {"sync_mode": 1}
	var all := [   # Its settings, how long its second animation is, and how they go on
		[none, 1.0, {"kind": "Blend1D", "goes": "Between" if old else "Shown", "reads": reads}],
		[on, 1.0, {"kind": "Blend1D"}],
		[on, 0.5, {"kind": "Blend1D", "goes": "All", "reads": reads}],
		[none.merged({"blend_mode": 1}), 1.0, {"kind": "Nearest", "goes": "Shown", "reads": reads}.merged({"carries": "Seconds"} if old else {})],
		[on.merged({"blend_mode": 1}), 1.0, {"kind": "Nearest"}],
		[on.merged({"blend_mode": 2}), 1.0, {"kind": "Nearest", "goes": "All", "carries": "Place", "reads": reads}],
	]
	if not old:
		all.append_array([[{"sync_mode": 2}, 1.0, {"kind": "Blend1D"}], [{"sync_mode": 2}, 0.5, {"kind": "Blend1D", "reads": reads}],
			[{"sync_mode": 3, "cyclic_length": 1.0}, 1.0, {"kind": "Blend1D"}], [{"sync_mode": 3, "cyclic_length": 1.5}, 0.5, {"kind": "Blend1D", "cycle": 1.5, "reads": reads}]])
	for one: Array in all:
		var guard := object({"Move": line([plays("walk"), plays("run")], one[0])}, {"walk": animation(1.0), "run": animation(one[1])}, {"blend_parameters": {"Move": "speed"}})
		var d := PurrBuildAnimator.describe(guard)
		var goes: Dictionary = d.motions[-1].duplicate()
		goes.erase("parameterX")
		goes.erase("children")
		check(d.faults.is_empty() and goes == one[2], "with %s and a run of %s s: %s, %s" % [one[0], one[1], goes, d.faults])
		var got := baked(d)
		check(got[0] == 0 and ("blendClocks" in got[1]) == (one[2] != {"kind": "Blend1D"}), "purr takes it: " + got[1])
		guard.free()
	# One in another that has times of its own has its own time there, which the other then has to keep
	var under := object({"Move": line([plays("walk"), line([plays("walk"), plays("walk")], none)], on)}, {"walk": animation(1.0)}, {"blend_parameters": {"Move": "x", "Move_1": "y"}})
	check(PurrBuildAnimator.describe(under).motions[-1].get("goes") == "All", "one that holds another's times keeps them: %s" % [PurrBuildAnimator.describe(under).motions[-1]])
	under.free()
	if not old:
		faults(object({"Move": line([plays("walk"), line([plays("walk")])], {"sync_mode": 2})}, {"walk": animation(1.0)}, {"blend_parameters": {"Move": "x", "Move_1": "y"}}),
			"PGD0204", ["BlendSpace1D `Move` of `Guard`", "no Cyclic Sync Mode", "Independent"])


# Called by a clip's method keys, as Godot plays them
class Heard extends Node3D:
	var at := 0
	var steps := []

	func step() -> void:
		steps.append(at)


# Where a clip as baked has the bone, and which of its events it passes, against Godot's own AnimationTree, a tick at a time
func as_godot(what: String, loop: int, settings: Dictionary, enabled := true, length := 1.0, rig := {}) -> void:
	var a := animation(length)
	a.loop_mode = loop as Animation.LoopMode
	a.track_set_enabled(0, enabled)
	var key := a.add_track(Animation.TYPE_METHOD)
	a.track_set_path(key, ".")
	a.track_insert_key(key, 0.31, {"method": &"step", "args": []})
	a.track_set_enabled(key, enabled)
	var state := plays("walk")
	for s: String in settings:
		state.set(s, settings[s])
	var guard := object({"Walk": state}, {"walk": a}, {}, Heard.new())
	connect_(guard, "Start", "Walk", {"advance_mode": 2})
	for s: String in rig:
		guard.get_child(0).set(s, rig[s])
	var d := PurrBuildAnimator.describe(guard)
	check(d.faults.is_empty() and d.clips.size() == 1, "%s: no fault: %s" % [what, d.faults])
	var clip: Dictionary = d.clips[0]
	var tree := guard.get_child(2) as AnimationTree
	tree.anim_player = ^"../AnimationPlayer"
	tree.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL
	tree.callback_mode_method = AnimationMixer.ANIMATION_CALLBACK_MODE_METHOD_IMMEDIATE
	root.add_child(guard)
	tree.active = true
	var steps := []
	for tick in 260:
		guard.at = tick
		tree.advance(1.0 / 60.0)   # The first is where it starts
		var time := tick / 60.0
		var godot: float = (guard.get_child(0) as Skeleton3D).get_bone_global_pose(0).origin.x
		var here := time
		if clip.loop:
			here = fposmod(time, clip.length)
			if clip.length - here < 0.0001:
				here = 0.0
		var ours := 0.0
		if clip.has("bytes"):
			var frame: float = clampf(here / clip.length, 0.0, 1.0) * (clip.frames - 1)
			var low := int(frame + 0.0001)
			var high: int = mini(low + 1, clip.frames - 1)
			ours = lerpf(clip.bytes.decode_float(24 + low * 40), clip.bytes.decode_float(24 + high * 40), maxf(frame - low, 0.0))
		# (where it jumps from its end to its start, one of the two is a hair's breadth on the other side)
		if absf(ours - godot) > 0.002 and not (absf(ours - godot) > 0.98 and minf(ours, godot) < 0.001):
			check(false, "%s: at tick %d the bone is at %.3f in Godot, and at %.3f in the match" % [what, tick, godot, ours])
			break
		for e: Dictionary in clip.events:
			var passed := func(t: float) -> int: return floori((t - e.time) / clip.length + 0.00001) if clip.loop else (0 if t >= e.time - 0.00001 else -1)
			for i: int in passed.call(time) - passed.call(time - 1.0 / 60.0):
				if time - e.time > -0.00001:
					steps.append(tick)
	check(steps.size() == guard.steps.size() and range(steps.size()).all(func(i: int) -> bool: return absi(steps[i] - guard.steps[i]) <= 1),
		"%s: its key is met at ticks %s in Godot, and %s in the match" % [what, guard.steps, steps])
	guard.free()


func played() -> void:
	for loop in 3:
		as_godot("loop %d" % loop, loop, {})
		as_godot("loop %d, backward" % loop, loop, {"play_mode": 1})
		for offset: float in [0.5, 0.2, -0.25]:
			for timeline: float in [1.0, 0.7, 2.0]:
				for more: Dictionary in [{"stretch_time_scale": false}, {"stretch_time_scale": true}, {"stretch_time_scale": false, "play_mode": 1}]:
					as_godot("a timeline of %s, offset %s, loop %d, %s" % [timeline, offset, loop, more], 0,
						more.merged({"use_custom_timeline": true, "timeline_length": timeline, "start_offset": offset, "loop_mode": loop}))
	as_godot("back and forth, of no whole frames", 2, {}, true, LENGTH)
	as_godot("tracks switched off", 1, {}, false)
	as_godot("a skeleton with a Motion Scale, as a retargeted model has", 0, {}, true, 1.0, {"motion_scale": 0.4})
	as_godot("a bone that's off", 0, {}, true, 1.0, {"bones/0/enabled": false})
	as_godot("a skeleton with Show Rest Only", 0, {}, true, 1.0, {"show_rest_only": true})
	root_as_godot()


# How far root motion goes, of a skeleton with a Motion Scale, against Godot's own
func root_as_godot() -> void:
	var guard := object({"Walk": plays("walk")}, {"walk": animation(1.0)}, {"apply_root_motion": true})
	connect_(guard, "Start", "Walk", {"advance_mode": 2})
	(guard.get_child(0) as Skeleton3D).motion_scale = 0.4
	var tree := guard.get_child(2) as AnimationTree
	tree.root_motion_track = ^"Rig:Root"
	var clip: Dictionary = PurrBuildAnimator.describe(guard).clips[0]
	tree.anim_player = ^"../AnimationPlayer"
	tree.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL
	root.add_child(guard)
	tree.active = true
	var gone := Vector3.ZERO
	for tick in 90:
		tree.advance(1.0 / 60.0)
		gone += tree.get_root_motion_position()
	var last: int = 24 + (clip.frames - 1) * 28
	var ours := Vector3(clip.bytes.decode_float(last), clip.bytes.decode_float(last + 4), clip.bytes.decode_float(last + 8))
	check(gone.length() > 1.0 and ours.is_equal_approx(gone), "root motion goes %s in Godot, and %s in the match" % [gone, ours])
	guard.free()


# A skeleton is bound by the names it's given, again when they're another controller's, of as many bones or not
func bones_bind() -> void:
	var runner := PurrRunner.new()
	var rig := Skeleton3D.new()
	rig.add_bone("Root")
	rig.add_bone("Tip")
	runner._slot_node = [rig]
	runner._slot_is_scene_node.resize(1)
	runner._slot_strayed.resize(1)
	var pose := PackedFloat32Array([1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 0, 0, 0, 0, 0, 1, 1, 1, 1])
	runner._apply_animator_poses([0, ["Root", "Tip"], pose])
	check(rig.get_bone_pose_position(0).x == 1 and rig.get_bone_pose_position(1).x == 2, "the bones by their names")
	runner._apply_animator_poses([0, ["Tip", "Root"], pose])
	check(rig.get_bone_pose_position(0).x == 2 and rig.get_bone_pose_position(1).x == 1, "another controller's bones, as many of them")
	runner.free()
	rig.free()


func _initialize() -> void:
	var walk := animation(LENGTH)
	event(walk, "step", [0.5, 3, "left"])
	var guard := object({"Walk": plays("walk"), "Idle": plays("idle"), "Jump": plays("idle"), "Swim": plays("idle")}, {"walk": walk, "idle": animation(1.0)})
	connect_(guard, "Start", "Idle", {"advance_mode": 2})
	connect_(guard, "Idle", "Walk", {"advance_mode": 2, "advance_expression": "speed >= 0.5 and not crouched && combo == 3", "priority": 5})
	connect_(guard, "Idle", "Jump", {"advance_mode": 2, "advance_condition": "go", "priority": 1})
	connect_(guard, "Idle", "Swim", {"advance_mode": 0, "advance_condition": "never"})
	connect_(guard, "Walk", "Idle", {"advance_mode": 2, "switch_mode": 2, "xfade_time": 0.25})
	var d := PurrBuildAnimator.describe(guard)
	check(d.faults.is_empty(), "no fault in a tree the match plays: %s" % str(d.faults))

	# Its last frame is its last pose, and the rate reaches it at the clip's end
	var clip: Dictionary = d.clips.filter(func(c: Dictionary) -> bool: return c.called == "walk")[0]
	var frames: int = clip.frames
	check(frames == 48, "a clip of 0.77 s has 48 frames, and had %d" % frames)
	var last: int = 24 + (frames - 1) * 40
	check(absf(clip.bytes.decode_float(last + 8) - 3.0) < 0.00001, "the last frame is the pose at the end")
	check(absf(clip.bytes.decode_float(24 + 40) - 1.0 / (frames - 1)) < 0.00001, "the frames are evenly spaced")
	var use := {"class": "Guard", "kind": "parameter", "name": "speed", "type": "Float", "layer": -1, "at": "guard.gd:3:5"}
	var step := {"function": "step", "type": "Godot.Signals.step", "fields": [{"name": "loud", "type": "float"}, {"name": "foot", "type": "string"}]}
	var got := baked(d, [use, use.merged({"name": "go", "type": "Trigger"}, true), use.merged({"kind": "state", "name": "Base.Walk", "type": ""}, true)], [step])
	var text: String = got[1]
	check(got[0] == 0, "purr bakes it: " + text)
	var rate := RegEx.create_from_string("length = 0\\.7[0-9]*, rate = ([0-9.]+), frames = 48").search(text)
	check(rate != null and absf(float(rate.get_string(1)) * LENGTH - 47) < 0.0001, "a rate that reaches frame 47 at 0.77 s: " + text)
	check("this.Send(Godot.Signals.step { loud = e.floatParameter, foot = e.clip.eventStrings[e.index] })" in text, "the clip's event is the signal: " + text)
	check("parameterNames = [\"go\", \"speed\", \"crouched\", \"combo\", \"never\"]" in text, "the lowest priority's transition is first, and a disabled one's name is there too: " + text)
	check(d.controller.states.all(func(s: Dictionary) -> bool: return s.name != "Idle" or s.transitions.size() == 2), "a disabled one is never taken: %s" % [d.controller.states])
	check("kind = Animator.ParameterKind.Trigger" in text, "a condition a script sets as a trigger is one: " + text)
	check("ConditionMode.GreaterOrEqual" in text and "ConditionMode.IfNot" in text and "ConditionMode.Equals" in text, "each part of an advance expression: " + text)

	# A name the scripts use that isn't in the tree, at the script's line
	for wrong: Array in [[{"name": "sped"}, ["PGD0201", "guard.gd:3:5", "Guard uses the parameter \"sped\"", "\"speed\"", "Advance Condition"]],
			[{"kind": "state", "name": "Wlak", "type": ""}, ["PGD0201", "guard.gd:3:5", "\"Wlak\"", "\"Idle\", \"Jump\", \"Swim\" and \"Walk\""]],
			[{"name": "crouched"}, ["PGD0201", "as a Float", "set_bool"]]]:
		got = baked(d, [use.merged(wrong[0], true)])
		check(got[0] != 0, "purr refuses %s: %s" % [wrong[0], got[1]])
		for w: String in wrong[1]:
			check(w in got[1], "it says `%s`: %s" % [w, got[1]])
	got = baked(d, [use.merged({"name": "sped"}, true)], [], "godot-csharp")
	check(got[0] != 0 and "PGC0092" in got[1] and "Use one of those" in got[1], "Godot C#'s own code: " + got[1])

	# An event that can't carry what it's sent with, and two with one hash
	got = baked(d, [], [{"function": "step", "type": "Godot.Signals.step", "fields": [{"name": "a", "type": "int"}, {"name": "b", "type": "int"}]}])
	check(got[0] != 0 and "PGD0202" in got[1] and "two ints" in got[1], "an event of two ints is refused: " + got[1])
	guard.free()
	var twice := animation(1.0)
	event(twice, "plumless", [])
	event(twice, "buckeroo", [])
	guard = object({"Walk": plays("walk")}, {"walk": twice})
	got = baked(PurrBuildAnimator.describe(guard), [], [{"function": "plumless", "type": "Godot.Signals.plumless"}, {"function": "buckeroo", "type": "Godot.Signals.buckeroo"}])
	check(got[0] != 0 and "PGD0202" in got[1] and "plumless" in got[1] and "buckeroo" in got[1] and "same hash" in got[1], "two events of one hash are refused: " + got[1])
	guard.free()

	# A 2D blend space, by its triangles
	var space := AnimationNodeBlendSpace2D.new()
	for p in [Vector2(0, 0), Vector2(1, 0), Vector2(0, 2)]:
		space.callv("add_blend_point", [plays("walk"), p, -1] + (["at %s" % p] if Engine.get_version_info().hex >= 0x040700 else []))   # A name, from 4.7 on
	guard = object({"Move": space}, {"walk": animation(1.0)}, {"blend_parameters": {"Move": "x,y"}})
	d = PurrBuildAnimator.describe(guard)
	check(d.faults.is_empty(), "a 2D blend space is taken: %s" % str(d.faults))
	got = baked(d)
	check(got[0] == 0 and "MotionKind.Triangles2D" in got[1] and "position = float2(0, 2)" in got[1] and "triangles = 1" in got[1], "its triangle: " + got[1])
	guard.free()
	# ...where the AnimationTree's own parameters are in the scene, from the start, as its conditions
	guard = object({"Move": space, "Hold": plays("walk")}, {"walk": animation(1.0)}, {"blend_parameters": {"Move": "x,y"}})
	connect_(guard, "Move", "Hold", {"advance_mode": AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO, "advance_condition": &"armed"})
	for child in guard.get_children():
		if child is AnimationTree:
			child.set("parameters/Move/blend_position", Vector2(0.5, 1.5))
			child.set("parameters/conditions/armed", true)
	d = PurrBuildAnimator.describe(guard)
	check(d.controller.parameters.map(func(p: Dictionary) -> Array: return [p.name, p.get("value", 0.0)]) == [["x", 0.5], ["y", 1.5], ["armed", 1.0]], "its parameters at first: %s" % str(d.controller.parameters))
	guard.free()
	faults(object({"Move": space}, {"walk": animation(1.0)}), "PGD0204", ["BlendSpace2D `Move`", "Blend Parameters", "move_x,move_y"])

	# A transition left at Enabled is for travel(): Godot never takes it by itself, and one with a condition is said
	guard = object({"Idle": plays("idle"), "Walk": plays("idle"), "Jump": plays("idle")}, {"idle": animation(1.0)})
	connect_(guard, "Start", "Idle", {"advance_mode": 2})
	connect_(guard, "Idle", "Walk")
	connect_(guard, "Walk", "Idle", {"switch_mode": 2})
	connect_(guard, "Idle", "Jump", {"advance_condition": "go"})
	d = PurrBuildAnimator.describe(guard)
	check(d.faults.is_empty() and d.controller.states.all(func(s: Dictionary) -> bool: return s.transitions.is_empty()), "none of them is taken: %s" % [d.controller.states])
	var idle := PurrBuildAnimator.never_taken(guard)
	check(idle.size() == 1 and "Idle to Jump" in idle[0] and "Advance Mode" in idle[0] and "Auto" in idle[0], "the one with a condition is said: %s" % [idle])
	guard.free()

	# ...and code may set what such a one names, as in Godot, where nothing comes of it: only what no transition names is refused
	guard = object({"Idle": plays("idle"), "Jump": plays("idle")}, {"idle": animation(1.0)})
	connect_(guard, "Start", "Idle", {"advance_mode": 2, "advance_condition": "ready"})
	connect_(guard, "Idle", "Jump", {"advance_condition": "go", "advance_expression": "speed > 2 and velocity.y < 0"})
	d = PurrBuildAnimator.describe(guard)
	check(d.faults.is_empty(), "an expression of a transition that's never taken is nothing to the match: %s" % [d.faults])
	got = baked(d, [use, use.merged({"name": "go", "type": "Bool"}, true), use.merged({"name": "ready", "type": "Bool"}, true)])
	check(got[0] == 0, "code sets what a transition at Enabled names: " + got[1])
	got = baked(d, [use.merged({"name": "sped"}, true)])
	check(got[0] != 0 and "PGD0201" in got[1] and "\"go\"" in got[1], "and no other: " + got[1])
	guard.free()

	# What the match can't play or read is an error, never left out
	faults(object({"Walk": plays("wlak")}, {"walk": animation(1.0)}), "PGD0204", ["`Walk`", "`wlak`", "AnimationPlayer"])
	faults(object({"Shoot": AnimationNodeBlendTree.new()}, {}), "PGD0204", ["`Shoot`", "AnimationNodeBlendTree", "BlendSpace1D"])
	for unread in ["velocity.length() > 1", "a or b", "speed > other", "speed >"]:
		guard = object({"Walk": plays("walk"), "Idle": plays("walk")}, {"walk": animation(1.0)})
		connect_(guard, "Idle", "Walk", {"advance_mode": 2, "advance_expression": unread})
		faults(guard, "PGD0203", ["`%s`" % unread, "Idle to Walk", "joined with `and`"])
	guard = object({}, {})
	guard.get_child(2).free()
	faults(guard, "PGD0204", ["has no AnimationTree"])

	# Root motion: how far the AnimationTree's Root Motion Track goes is the object's, in its own space, and that bone stays
	guard = object({"Walk": plays("walk")}, {"walk": animation(1.0)}, {"apply_root_motion": true})
	(guard.get_child(0) as Node3D).transform = Transform3D(Basis(Vector3.UP, PI / 2).scaled(Vector3.ONE * 0.5), Vector3(0, 5, 0))
	(guard.get_child(2) as AnimationTree).root_motion_track = ^"Rig:Root"
	d = PurrBuildAnimator.describe(guard)
	check(d.faults.is_empty(), "root motion is taken: %s" % str(d.faults))
	clip = d.clips[0]
	check(clip.rooted and clip.tracks == 0 and clip.trackOf == [-1] and clip.bytes.size() == 24 + 61 * 28, "a clip of root motion alone: %s" % str(clip.keys()))
	for i in 7:
		check(absf(clip.bytes.decode_float(24 + 60 * 28 + i * 4) - [1.5, 1.0, -0.5, 0.0, 0.0, 0.0, 1.0][i]) < 0.00001, "how far it went, by the skeleton's turn and size, %d" % i)
	got = baked(d)
	check(got[0] == 0 and "rooted = true" in got[1], "purr takes its root motion: " + got[1])
	guard.free()
	# ...which would move nothing with no track, a track of no bone, or one no animation has
	faults(object({"Walk": plays("walk")}, {"walk": animation(1.0)}, {"apply_root_motion": true}), "PGD0204", ["`Guard`", "no Root Motion Track", "Root Motion > Track"])
	for wrong: Array in [[^"Rig:Hips", "of `Hips`, a bone its Skeleton3D"], [^"Rig", "none of the animations its states play has"]]:
		guard = object({"Walk": plays("walk")}, {"walk": animation(1.0)}, {"apply_root_motion": true})
		(guard.get_child(2) as AnimationTree).root_motion_track = wrong[0]
		faults(guard, "PGD0204", [wrong[1]])
	# A character walks by its shape, over the slopes it may stand on
	var person := CharacterBody3D.new()
	person.floor_max_angle = deg_to_rad(30.0)
	guard = object({"Walk": plays("walk")}, {"walk": animation(1.0)}, {"apply_root_motion": true}, person)
	(guard.get_child(2) as AnimationTree).root_motion_track = ^"Rig:Root"
	var shape := CollisionShape3D.new()
	shape.shape = CapsuleShape3D.new()
	shape.position = Vector3(0, 1, 0)
	guard.add_child(shape)
	var walks := PurrBuildAnimator.component_expr(PurrBuildAnimator.describe(guard))
	check("applyRootMotion = true" in walks and "Animator.RootMotionWalks { slopeLimit = 30" in walks and "radius = 0.5" in walks and "height = 2" in walks and "offset = float3(0" in walks,
		"a character's root motion walks it: " + walks)
	guard.free()

	# Where the skeleton is under the object, which IK's places are put in the bones' space by, and a humanoid's bones by
	# Godot's names for them, facing where its left and its right say
	guard = object({"Walk": plays("walk")}, {"walk": animation(1.0)})
	d = PurrBuildAnimator.describe(guard)
	check(not d.controller.has("rigPosition") and not d.controller.has("human") and not d.controller.has("forward"), "a skeleton at the object, of no humanoid: %s" % [d.controller.keys()])
	var rig := guard.get_child(0) as Skeleton3D
	rig.transform = Transform3D(Basis(Vector3.UP, PI / 2).scaled(Vector3.ONE * 0.5), Vector3(0, 5, 0))
	for side: Array in [["LeftUpperArm", Vector3(0, 0, 1)], ["RightUpperArm", Vector3(0, 0, -1)], ["RightHand", Vector3(0, 0, -2)]]:
		rig.set_bone_rest(rig.add_bone(side[0]), Transform3D(Basis.IDENTITY, side[1]))
	d = PurrBuildAnimator.describe(guard)
	check(d.controller.rigPosition == [0.0, 5.0, 0.0] and absf(d.controller.rigRotation[1] - sqrt(0.5)) < 0.00001 and absf(d.controller.rigScale[0] - 0.5) < 0.00001,
		"where the skeleton is: %s %s %s" % [d.controller.rigPosition, d.controller.rigRotation, d.controller.rigScale])
	check(d.controller.human.size() == 55 and d.controller.human[13] == 1 and d.controller.human[14] == 2 and d.controller.human[18] == 3 and d.controller.human[10] == -1,
		"a humanoid's arms and hand, and no head: %s" % [d.controller.human])
	check(Vector3(d.controller.forward[0], d.controller.forward[1], d.controller.forward[2]).is_equal_approx(Vector3(-1, 0, 0)), "it faces -x: %s" % [d.controller.forward])
	got = baked(d)
	check(got[0] == 0 and "rigged = true" in got[1] and "rigPosition = float3(0, 5, 0)" in got[1] and "forward = float3(-1, 0, 0)" in got[1], "purr takes all of it: " + got[1])
	# A bone the skeleton hasn't, at the script's line
	got = baked(d, [use.merged({"kind": "bone", "name": "RihgtHand", "type": ""}, true)])
	check(got[0] != 0 and "guard.gd:3:5" in got[1] and "RihgtHand" in got[1] and "skeleton" in got[1], "a bone's name misspelled: " + got[1])
	guard.free()

	# With no PurrAnimator the tree is this machine's own
	guard = object({"Shoot": AnimationNodeBlendTree.new()}, {})
	guard.get_child(3).free()
	check(PurrBuildAnimator.describe(guard).is_empty(), "a tree with no PurrAnimator isn't the match's")
	guard.free()
	bones_bind()
	one_tree_of_many()
	how_spaces_go()
	await process_frame   # (a tree plays from the first frame on)
	played()
	if not failed:
		print("passed: what the bake takes of an AnimationTree, and what it refuses")
	quit(1 if failed else 0)
