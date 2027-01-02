## A simulated node's `PurrAnimator` as authored content for purr (`animators.purrbake`):
## its `AnimationTree`'s state machine, its `Skeleton3D`'s bones and its `AnimationPlayer`'s clips, sampled. purr makes the
## rows of packages/animator from it, checks the names the scripts use and sends the clips' events. Shared by the
## GDScript (`PurrBuild`/`PurrLower`) and Godot C# (`PurrBuildCSharp`) front ends.
@tool
class_name PurrBuildAnimator
extends RefCounted


## The file beside game.purr that purr bakes
const FILE := "animators.purrbake"

## The codes of what can't be taken, GDScript's and Godot C#'s
const UNREAD_EXPRESSION: Array[String] = ["PGD0203", "PGC0094"]
const UNPLAYED: Array[String] = ["PGD0204", "PGC0095"]

const BLEND_PARAMETERS := "the PurrAnimator's Blend Parameters"


## What the match plays for `node`: {purr_name, apply_root_motion, speed, controller (its JSON), clips ([its JSON and
## `bytes`]), walks (a character's, as Animator.RootMotionWalks has it), own_place (whether it's
## a body, which a Transform beside it follows), faults ([codes, message]), at (the scene's file)}.
## {} for a node with no PurrAnimator, whose AnimationTree is this machine's own
static func describe(node: Node, node_key := "") -> Dictionary:
	if node == null:
		return {}
	var purr_anim := _find_purr_animator(node)
	if purr_anim == null:
		return {}
	var name_ := str(node.name)
	var d := {"purr_name": "", "faults": [], "clips": [], "controller": {}, "at": _scene_of(node),
		"apply_root_motion": bool(_read_prop(purr_anim, "apply_root_motion", "ApplyRootMotion", _read_prop(purr_anim, "applyRootMotion", "", false))),
		"speed": float(_read_prop(purr_anim, "speed", "Speed", 1.0))}
	var tree := _find_animation_tree(node, purr_anim)
	var why := ""
	var sm := _find_state_machine(tree.tree_root) if tree != null else null
	if tree == null:
		why = "has no AnimationTree. Add one beside it, and make its Tree Root an AnimationNodeStateMachine"
	elif tree.tree_root == null:
		why = "plays an AnimationTree that's empty. Make its Tree Root an AnimationNodeStateMachine"
	elif sm == null:
		why = "plays an AnimationTree whose root is an %s, and the match plays a state machine alone. Make its Tree Root an AnimationNodeStateMachine" % tree.tree_root.get_class()
	if why != "":
		d.faults.append([UNPLAYED, "The PurrAnimator of `%s` %s." % [name_, why]])
		return d
	var player := _find_animation_player(node, tree)

	var triggers := {}
	var trig_val = _read_prop(purr_anim, "triggers", "Triggers", [])
	if trig_val is PackedStringArray or trig_val is Array:
		for t in trig_val:
			triggers[str(t).strip_edges()] = true

	var skeleton: Skeleton3D = null if node is Node2D else _find_skeleton(node)
	var rig := _rig_of(node as Node3D, skeleton) if skeleton != null else {}
	var raw_id := node_key if node_key != "" else name_
	if tree.tree_root.resource_path != "":
		raw_id = tree.tree_root.resource_path.get_file().get_basename()
	var far := skeleton.motion_scale if skeleton != null else 1.0
	var still := _still_bones(skeleton)
	d["id"] = _sanitize_ident(raw_id) + "_" + str(_hash31(raw_id + "|" + name_ + ("" if rig.is_empty() else str(rig)) + ("" if far == 1.0 and still.is_empty() else str(far, still))))
	d["purr_name"] = "K_" + d.id
	d["player"] = player
	d["tree"] = tree
	d["plays"] = []        # a clip each: {row, animation, pieces}
	d["blend"] = _blend_parameters(_read_prop(purr_anim, "blend_parameters", "BlendParameters", {}))
	d["parameters"] = {}   # name: its JSON
	d["motions"] = []
	d["clip_of"] = {}      # animation: its clip's row
	d["node"] = name_
	d["flat"] = node is Node2D
	d["object"] = node
	d["bone_of"] = {}
	if d.flat:
		_rig_2d(d, node as Node2D, sm)
	else:
		d["bones"] = _extract_skeleton(skeleton)
		d["motion_scale"] = far
		d["still"] = still
		for i: int in d.bones.size():
			d.bone_of[d.bones[i].name] = i
	d["root"] = {} if d.flat else _root_motion(d, node, tree, skeleton)
	d["walks"] = _walks(node)
	d["own_place"] = node is CollisionObject3D or node is CollisionObject2D
	if d.apply_root_motion and d.flat:   # (Godot takes root motion from 3D tracks alone)
		d.faults.append([UNPLAYED, "`%s` has Apply Root Motion on, and Godot has root motion for 3D alone. Turn it off, and move `%s` in simulated code." % [name_, name_]])
	elif d.apply_root_motion and d.root.is_empty() and tree.root_motion_track.is_empty():
		d.faults.append([UNPLAYED, ("`%s` has Apply Root Motion on, and its AnimationTree has no Root Motion Track, so nothing would move it. " + \
			"Choose the root bone's track in the AnimationTree's Root Motion > Track, or turn Apply Root Motion off.") % name_])

	var states := []
	var state_index := {}
	for sname in _collect_state_names(sm):
		state_index[sname] = states.size()
		states.append({"name": sname, "motion": _bake_motion(d, sm.get_node(sname), sname), "transitions": []})
	if states.is_empty():
		d.faults.append([UNPLAYED, "The AnimationTree of `%s` has no states. Add one to its state machine." % name_])
		return d

	# Godot takes a transition of the lowest priority first, and of one priority the first added
	var order := range(sm.get_transition_count())
	order.sort_custom(func(a: int, b: int) -> bool:
		var pa := sm.get_transition(a).priority
		var pb := sm.get_transition(b).priority
		return pa < pb if pa != pb else a < b)
	var default_state := 0
	var anys := []
	for i: int in order:
		var from_name := str(sm.get_transition_from(i))
		var to_name := str(sm.get_transition_to(i))
		var tr := sm.get_transition(i)
		if from_name == "Start":
			default_state = int(state_index.get(to_name, default_state))
			continue
		var is_any := from_name == "Any" or from_name == "AnyState"
		var is_exit := to_name == "End" or to_name == "Exit"
		if (not is_any and not state_index.has(from_name)) or (not is_exit and not state_index.has(to_name)) \
				or tr.advance_mode != AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO:   # (an Enabled one is travel()'s alone)
			continue
		var t := {"conditions": []}
		if is_exit:
			t["exit"] = true
		else:
			t["destination"] = state_index[to_name]
		var adv_cond := str(tr.advance_condition).strip_edges()
		if adv_cond != "":
			t.conditions.append({"mode": "If", "parameter": _parameter(d, adv_cond, "Flag")})
		_read_advance_expression(d, str(tr.advance_expression).strip_edges(), "%s to %s" % [from_name, to_name], t.conditions)
		t["duration"] = maxf(float(tr.xfade_time), 0.0)
		if tr.switch_mode == AnimationNodeStateMachineTransition.SWITCH_MODE_AT_END \
				and not _at_end(t.conditions, null if is_any else sm.get_node(from_name), d.player, from_name, t.duration, tr.break_loop_at_end):
			continue
		if is_any:
			t["canTransitionToSelf"] = false
			anys.append(t)
		else:
			states[state_index[from_name]].transitions.append(t)
	# Code may set whatever the tree's transitions name, as in Godot: those the match never takes too, and it doesn't matter
	# then whether it can read their expressions
	var named := {"node": name_, "parameters": d.parameters, "faults": []}
	for i: int in order:
		var tr := sm.get_transition(i)
		if str(tr.advance_condition).strip_edges() != "":
			_parameter(named, str(tr.advance_condition).strip_edges(), "Flag")
		_read_advance_expression(named, str(tr.advance_expression).strip_edges(), "", [])

	if d.apply_root_motion and not d.root.is_empty() and not d.clips.any(func(c: Dictionary) -> bool: return c.get("rooted", false)):
		d.faults.append([UNPLAYED, ("`%s` has Apply Root Motion on, and none of the animations its states play has its AnimationTree's Root Motion Track, `%s`, " + \
			"so nothing would move it. Choose a track they have, or turn Apply Root Motion off.") % [name_, d.root.path]])

	for p: Dictionary in d.parameters.values():
		if p.kind == "Flag" and triggers.has(p.name):
			p.kind = "Trigger"
	_at_first(d, tree, sm)
	d.controller = {"name": d.purr_name, "called": "%s's AnimationTree" % name_, "at": d.at, "parameters": d.parameters.values(),
		"layers": [{"name": "Base", "anys": anys}], "machines": [{"defaultState": default_state}], "states": states,
		"motions": d.motions, "bones": d.bones}
	if d.has("clocks"):
		d.controller["blendClocks"] = true
	d.controller.merge(rig)
	if skeleton != null:
		d.controller.merge(_human_of(d.bones, skeleton))
	return d


## What `describe` said, by a name of its own among `baked` ({name: what it said}), where it's put: nodes of one name can share
## an AnimationTree and have clips or parameters of their own. Those that are alike all through share one controller
static func apart(desc: Dictionary, baked: Dictionary) -> Dictionary:
	var id: String = desc.get("id", "")
	var at := 1
	while id != "" and baked.has(desc.purr_name) and not _alike(desc, baked[desc.purr_name]):
		at += 1
		desc = _with_id(desc, "%s_%d" % [id, at])
	if id != "":
		baked[desc.purr_name] = desc
	return desc


static func _alike(a: Dictionary, b: Dictionary) -> bool:
	return a.clips == b.clips and _of_where(a.controller) == _of_where(b.controller) and a.get("looks", {}) == b.get("looks", {})


# (what's said of a controller is of the first node that has it)
static func _of_where(controller: Dictionary) -> Dictionary:
	return controller.merged({"called": "", "at": ""}, true)


static func _with_id(desc: Dictionary, id: String) -> Dictionary:
	var out := desc.duplicate()
	var renamed := func(clip: String) -> String: return "C_" + id + clip.trim_prefix("C_" + desc.id)
	out.merge({"id": id, "purr_name": "K_" + id}, true)
	out["clips"] = desc.clips.map(func(clip: Dictionary) -> Dictionary:
		return clip.merged({"name": renamed.call(clip.name)}, true).merged({"file": "clips/%s.clip" % renamed.call(clip.name)} if clip.has("file") else {}, true))
	var of_clip := func(one: Dictionary) -> Dictionary: return one.merged({"clip": renamed.call(one.clip)}, true) if one.has("clip") else one
	out["controller"] = {} if desc.controller.is_empty() else desc.controller.merged({"name": out.purr_name, "motions": desc.controller.motions.map(of_clip)}, true)
	if out.controller.has("lookSets"):
		out.controller["lookSets"] = desc.controller.lookSets.map(of_clip)
	return out


## The `Animator.Animated { ... }` component of a node with what `describe` said of it, or of none
static func component_expr(desc: Dictionary) -> String:
	return ", ".join(components(desc))


## ...each by itself: it, and what its root motion goes by
static func components(desc: Dictionary) -> PackedStringArray:
	if desc.get("purr_name", "") == "":
		return ["Animator.Animated"]
	var parts := PackedStringArray()
	parts.append("controller = Animator.Controller.%s" % str(desc.purr_name))
	if bool(desc.get("apply_root_motion", false)):
		parts.append("applyRootMotion = true")
	var spd := float(desc.get("speed", 1.0))
	if absf(spd - 1.0) > 0.00001:
		parts.append("speed = %s" % _fmt_float(spd))
	var walks: String = desc.get("walks", "")
	var out := PackedStringArray(["Animator.Animated { %s }" % ", ".join(parts)])
	if walks != "":
		out.append("Animator.RootMotionWalks { %s }" % walks)
	if desc.get("own_place", false):
		out.append("Animator.RootMovesBody")
	return out


## Writes what purr bakes beside `source`'s game.purr: animators.purrbake, and the clips' samples in clips/. `players` are
## {controller, classes}, `uses` the names the scripts use of an animator and `events` the game's that a clip's can be, as
## purr takes them (compiler/src/bake_animators.h); `host` is the front end's id. What's left of another build goes. What
## went wrong, or ""
static func write(descs: Array, source: String, host: String, players: Array, uses: Array, events: Array) -> String:
	var controllers := []
	var clips := []
	var files := {}
	var seen := {}
	for desc: Dictionary in descs:
		if desc.get("purr_name", "") == "" or seen.has(desc.purr_name):
			continue
		seen[desc.purr_name] = true
		controllers.append(desc.controller)
		for clip: Dictionary in desc.clips:
			var row := clip.duplicate()
			row.erase("bytes")
			clips.append(row)
			if row.has("file"):
				files[str(row.file).get_file()] = clip.bytes
	var folder := source.path_join("clips")
	if DirAccess.dir_exists_absolute(ProjectSettings.globalize_path(folder)):
		for file in DirAccess.get_files_at(folder):
			if file.get_extension() == "clip" and not files.has(file):
				DirAccess.remove_absolute(ProjectSettings.globalize_path(folder.path_join(file)))
	elif not files.is_empty():
		DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(folder))
	for file: String in files:
		var wrong := PurrBuildBaked.write_bytes(folder.path_join(file), files[file])
		if wrong != "":
			return wrong
	return PurrBuildBaked.write(source, FILE, host, "animators", {} if controllers.is_empty() else {
		"controllers": controllers, "clips": clips, "players": players, "uses": uses, "clipEvents": events}, ["controllers", "uses"])


## Adds to what `describe` said what its animations change that the match doesn't have (a sprite, a colour, a light), which
## each machine plays by itself (runtime/animator_looks.gd): `looks`, which godot.json has for it, and in the controller's JSON
## that the match tells its clips, and what stays of the looks a state leaves: all of it where the tree isn't Deterministic,
## and where it is what a Discrete track set.
## `in_match(node, property)`: whether the match has that
static func look(d: Dictionary, in_match: Callable) -> void:
	var player: AnimationPlayer = d.get("player")
	var base := player.get_node_or_null(player.root_node) if player != null else null
	if base == null or d.controller.is_empty():
		return
	var tree: AnimationTree = d.tree
	var played := {}   # an animation: what's of it here, {at: its place among `animations`, tracks}
	var animations := []
	# (Godot has what none of the played ones sets at rest too, where the tree is Deterministic)
	for called: String in d.plays.map(func(one: Dictionary) -> String: return one.animation) + Array(player.get_animation_list() if tree.deterministic else ["RESET"]):
		var anim := _lookup_animation(player, called)
		if played.has(called) or anim == null:
			continue
		var tracks := range(anim.get_track_count()).filter(func(t: int) -> bool: return _is_look(d, base, anim, t, in_match))
		played[called] = {"at": -1 if tracks.is_empty() else animations.size(), "tracks": tracks}
		if not tracks.is_empty():
			animations.append({"called": called, "tracks": tracks})
	if animations.is_empty():
		return
	var clips := []
	for i: int in d.clips.size():
		clips.append({"called": d.clips[i].called, "plays": played[d.plays[i].animation].at, "length": d.clips[i].length, "loop": d.clips[i].loop,
			"pieces": [] if _whole(d.plays[i].pieces) else d.plays[i].pieces, "sets": {}})
	d["looks"] = {"player": str(d.object.get_path_to(player)), "deterministic": tree.deterministic, "discrete": tree.callback_mode_discrete,
		"always": animations.any(func(one: Dictionary) -> bool: return one.tracks.any(func(t: int) -> bool: return _shines(base, _lookup_animation(player, one.called).track_get_path(t)))),
		"animations": animations, "clips": clips}
	d.controller["tellsClips"] = true
	# What only some of the clips change, by sets that the same ones do
	var of := {}   # a thing that changes: [the clips that change it, whether it's one or another, those after which it's at rest]
	var stays := {}
	for i: int in clips.size():
		var anim := _lookup_animation(player, d.plays[i].animation)
		for t: int in played[d.plays[i].animation].tracks:
			var thing := _thing(anim, t)
			var its: Array = of.get_or_add(thing, [[], false, []])
			its[0].append(i)
			its[1] = its[1] or _swaps(anim, t, tree)
			if not tree.deterministic or _by_keys(anim, t, tree):
				stays[thing] = true
			else:
				its[2].append(i)
	var sets := []
	for thing: String in stays:
		if of[thing][0].size() < clips.size() and not sets.has(of[thing]):
			sets.append(of[thing])
	if sets.is_empty():
		return
	d.looks["sets"] = sets.size()
	d.controller["lookSets"] = []
	for s: int in sets.size():
		var made := {}   # an animation: the place of the copy with the set alone
		for i: int in sets[s][0]:
			var called: String = "RESET" if i in sets[s][2] else d.plays[i].animation
			var anim := _lookup_animation(player, called)
			if not made.has(called):
				var tracks: Array = [] if anim == null else played[called].tracks.filter(func(t: int) -> bool: return of.get(_thing(anim, t)) == sets[s])
				made[called] = -1 if tracks.is_empty() else animations.size()
				if not tracks.is_empty():
					animations.append({"called": called, "tracks": tracks})
			clips[i].sets[str(s)] = made[called]
			d.controller.lookSets.append({"clip": d.clips[i].name, "set": s, "swaps": sets[s][1]})
	for state: Dictionary in d.controller.states:
		state["leaves"] = true


# Whether a track of an animation changes what this machine shows and the match doesn't have
static func _is_look(d: Dictionary, base: Node, anim: Animation, t: int, in_match: Callable) -> bool:
	var path := anim.track_get_path(t)
	var type := anim.track_get_type(t)
	if not anim.track_is_enabled(t) or type in [Animation.TYPE_METHOD, Animation.TYPE_AUDIO, Animation.TYPE_ANIMATION] or (not d.root.is_empty() and path == d.root.path):
		return false
	var node := base.get_node_or_null(NodePath(path.get_concatenated_names()))
	if node == null:
		return false
	var bones: bool = type in [Animation.TYPE_POSITION_3D, Animation.TYPE_ROTATION_3D, Animation.TYPE_SCALE_3D]
	if bones and path.get_subname_count() > 0:   # Those of the rig are the match's, whichever skeleton the path names
		return node is Skeleton3D and not d.bone_of.has(str(path.get_subname(0))) and node != _find_skeleton(d.object)
	if type == Animation.TYPE_BLEND_SHAPE:
		return true
	if not bones and path.get_subname_count() == 0:
		return false
	var property := "position" if bones else str(path.get_subname(0))
	var moves := property in PurrBuild.MOVED_BY_TRACK
	if moves and (node == d.object or d.bone_of.has(node)) or (node is Skeleton3D and property.begins_with("bones/")):
		return false
	return not in_match.call(node, property)


# What a track changes, the same in every animation that does
static func _thing(anim: Animation, t: int) -> String:
	var type := anim.track_get_type(t)
	return "%s %s" % [0 if type in [Animation.TYPE_VALUE, Animation.TYPE_BEZIER] else type, anim.track_get_path(t)]


# Whether a track's values are one or another, with nothing between them
static func _swaps(anim: Animation, t: int, tree: AnimationTree) -> bool:
	if anim.track_get_type(t) != Animation.TYPE_VALUE or anim.track_get_key_count(t) == 0:
		return false
	return typeof(anim.track_get_key_value(t, 0)) in [TYPE_OBJECT, TYPE_NIL, TYPE_NODE_PATH, TYPE_DICTIONARY] or _by_keys(anim, t, tree)


# Whether a track sets its values key by key
static func _by_keys(anim: Animation, t: int, tree: AnimationTree) -> bool:
	return anim.track_get_type(t) == Animation.TYPE_VALUE and anim.value_track_get_update_mode(t) == Animation.UPDATE_DISCRETE \
		and tree.callback_mode_discrete != AnimationMixer.ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS


# Whether what a track changes may show where the thing itself isn't on a screen: a light, a sound, a field of a script's
static func _shines(base: Node, path: NodePath) -> bool:
	var node := base.get_node(NodePath(path.get_concatenated_names()))
	var lit := func(n: Node) -> bool: return n is Light3D or n is Light2D
	return not (node is GeometryInstance3D or node is Sprite3D or (node is CanvasItem and not lit.call(node)) or node.get_class() == "Node3D") \
		or node.find_children("*", "", true, false).any(lit)


# Whether a clip plays its animation as it is
static func _whole(pieces: Array) -> bool:
	return pieces.size() == 1 and pieces[0][0] == pieces[0][2] and pieces[0][1] == pieces[0][3]


## What godot.json has for the runner of the animators baked: {a controller: its `looks`}
static func looks_of(descs: Array) -> Dictionary:
	var out := {}
	for desc: Dictionary in descs:
		if desc.has("looks"):
			out[desc.purr_name] = desc.looks
	return out


# The scene file a node is of, from the project's folder: where a message about its animator is
static func _scene_of(node: Node) -> String:
	var at := node
	while at != null and at.scene_file_path == "":
		at = at.owner if at.owner != null else at.get_parent()
	return at.scene_file_path.trim_prefix("res://") if at != null else ""


# Adds when a transition At End of a state goes: once no more of its animation is left than it fades for, and from then on.
# False for a loop's that never does, having no end without Break Loop At End
static func _at_end(conditions: Array, state: AnimationNode, player: AnimationPlayer, called: String, fade: float, breaks: bool) -> bool:
	var loop := _loop_of(state, player, called)
	var all := _points(state, called, player)
	if all.size() > 1 and all.any(func(one: Dictionary) -> bool: return one.loop != all[0].loop) and not breaks:   # Never while it shows one that loops most
		conditions.append({"mode": "LessOrEqual", "of": "Ends", "threshold": fade + 0.0001})
		return true
	if all.any(func(one: Dictionary) -> bool: return one.loop):
		if not breaks:
			return false
		fade = maxf(fade, 1.0 / Engine.physics_ticks_per_second)   # Before it starts over
	fade += 0.0001   # (the time left is a float's)
	if loop == Animation.LOOP_PINGPONG:   # Its end is where it turns, halfway through its clip
		var turn: float = _pieces(state, _lookup_animation(player, _animation_of(state, called)))[-1][1] * 0.5
		conditions.append({"mode": "GreaterOrEqual", "of": "Seconds", "threshold": turn - fade})
		conditions.append({"mode": "LessOrEqual", "of": "Seconds", "threshold": turn + fade})
	else:
		conditions.append({"mode": "LessOrEqual", "of": "Ending", "threshold": fade})
	return true


# How a state loops; a blend space as its first point does, as the match has it (MotionLoops)
static func _loop_of(state: AnimationNode, player: AnimationPlayer, called: String) -> int:
	if state is AnimationNodeBlendSpace1D or state is AnimationNodeBlendSpace2D:
		if state.call("get_blend_point_count") == 0:
			return Animation.LOOP_NONE
		return mini(_loop_of(state.call("get_blend_point_node", 0), player, called + "_0"), Animation.LOOP_LINEAR)
	if not (state is AnimationNodeAnimation):
		return Animation.LOOP_NONE
	if state.use_custom_timeline:
		return state.loop_mode
	var anim := _lookup_animation(player, _animation_of(state, called))
	return anim.loop_mode if anim != null else Animation.LOOP_NONE


## What the match plays of the AnimationTree of a node's PurrAnimator that has settings of its own (PurrBuildSettings): {its name, for a
## warning: [it]}
static func parts_of(node: Node, who: String) -> Dictionary:
	var tree := _tree_of(node)
	var sm := _find_state_machine(tree.tree_root) if tree != null else null
	if sm == null:
		return {}
	var out := {"%s's AnimationTree" % who: [tree, sm]}
	for name in _collect_state_names(sm):
		out["%s's state %s" % [who, name]] = [sm.get_node(name)]
	for i in sm.get_transition_count():
		if str(sm.get_transition_from(i)) != "Start" and str(sm.get_transition_to(i)) != "End":
			out["%s's transition from %s to %s" % [who, sm.get_transition_from(i), sm.get_transition_to(i)]] = [sm.get_transition(i)]
	return out


## What a node's PurrAnimator has that the match can't play as Godot does: {whose it is, for a warning: what it has}
static func out_of_step(node: Node, who: String) -> Dictionary:
	var tree := _tree_of(node)
	var sm := _find_state_machine(tree.tree_root) if tree != null else null
	var out := {}
	for name in (_collect_state_names(sm) if sm != null else []):
		var what := _out_of_step(sm.get_node(name), name, _find_animation_player(node, tree))
		if what != "":
			out["%s's state %s" % [who, name]] = what
	var observed := []   # (from Godot 4.8 on)
	for one: Dictionary in (tree.get_property_list() if sm != null else []):
		if one.name.begins_with("parameters/") and one.name.ends_with("/observer") and tree.get(one.name) != null:
			observed.append(one.name.trim_prefix("parameters/").trim_suffix("/observer"))
	if not observed.is_empty():
		out["%s's AnimationTree" % who] = "an Observer on %s, which hears nothing under a PurrAnimator. Read the blend position in code instead." % " and ".join(observed)
	return out


## Whether one of the animations that a node's PurrAnimator plays moves a bone or a node that another doesn't, which is where it
## matters to the match whether its AnimationTree is Deterministic
static func moves_apart(node: Node) -> bool:
	var tree := _tree_of(node)
	var sm := _find_state_machine(tree.tree_root) if tree != null else null
	var all := []
	for name in (_collect_state_names(sm) if sm != null else []):
		_moves_of(sm.get_node(name), name, _find_animation_player(node, tree), all)
	return all.any(func(one: Dictionary) -> bool: return one != all[0])


static func _moves_of(state: AnimationNode, called: String, player: AnimationPlayer, all: Array) -> void:
	if state is AnimationNodeBlendSpace1D or state is AnimationNodeBlendSpace2D:
		for i: int in state.call("get_blend_point_count"):
			_moves_of(state.call("get_blend_point_node", i), "%s_%d" % [called, i], player, all)
	elif state is AnimationNodeAnimation:
		var anim := _lookup_animation(player, _animation_of(state, called))
		var base := player.get_node_or_null(player.root_node) if player != null else null
		var moves := {}
		for t in (anim.get_track_count() if anim != null else 0):
			var path := anim.track_get_path(t)
			var type := anim.track_get_type(t)
			var at := base.get_node_or_null(NodePath(path.get_concatenated_names())) if base != null else null
			if at != null and PurrBuild._is_shape(at):   # (whose place is set as its size is: PurrLowerCurves)
				continue
			if anim.track_is_enabled(t) and (type in [Animation.TYPE_POSITION_3D, Animation.TYPE_ROTATION_3D, Animation.TYPE_SCALE_3D] or (type in [Animation.TYPE_VALUE, Animation.TYPE_BEZIER]
					and path.get_subname_count() > 0 and (path.get_subname(0) in PurrBuild.MOVED_BY_TRACK or str(path.get_subname(0)).begins_with("bones/")))):
				moves["%s %s" % [type, path]] = true
		all.append(moves)


# A blend space's Sync Mode, as Godot has it from 4.7 on
enum { NO_SYNC, INDEPENDENT, CYCLIC_MUTABLE, CYCLIC_CONSTANT }
# ...and its Blend Mode
enum { INTERPOLATED, DISCRETE, CARRY }


static func _sync_of(space: AnimationNode) -> int:
	var mode: Variant = space.get("sync_mode")
	return int(mode) if mode != null else INDEPENDENT if space.get("sync") else NO_SYNC


static func _is_blend(node: AnimationNode) -> bool:
	return node is AnimationNodeBlendSpace1D or node is AnimationNodeBlendSpace2D


# A clip there and back is a round twice as long, whose place isn't that of one that goes one way, or of another length's
static func _out_of_step(space: AnimationNode, called: String, player: AnimationPlayer) -> String:
	if not _is_blend(space):
		return ""
	for i: int in space.call("get_blend_point_count"):
		var under := _out_of_step(space.call("get_blend_point_node", i), "%s_%d" % [called, i], player)
		if under != "":
			return under
	var all := _points(space, called, player)
	var carries := int(space.get("blend_mode")) == CARRY
	if not (carries or _sync_of(space) >= CYCLIC_MUTABLE) or not all.any(func(one: Dictionary) -> bool: return one.back):
		return ""
	if not all.all(func(one: Dictionary) -> bool: return one.back):
		return "Ping-Pong animations beside others, which the match doesn't play as Godot does. Make them all Ping-Pong."
	if carries and not all.all(func(one: Dictionary) -> bool: return is_equal_approx(one.length, all[0].length)):
		return "Ping-Pong animations of different lengths, which the match doesn't play as Godot does. Make them the same length."
	return ""


# The animations of a state, or of a blend space's point, as their clips are: how long each, whether it loops, and whether there and back
static func _points(state: AnimationNode, called: String, player: AnimationPlayer) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	if _is_blend(state):
		for i: int in state.call("get_blend_point_count"):
			out.append_array(_points(state.call("get_blend_point_node", i), "%s_%d" % [called, i], player))
	elif state is AnimationNodeAnimation:
		var anim := _lookup_animation(player, _animation_of(state, called))
		if anim != null:
			var loop: int = state.loop_mode if state.use_custom_timeline else anim.loop_mode
			out.append({"length": _pieces(state, anim)[-1][1], "loop": loop != Animation.LOOP_NONE, "back": loop == Animation.LOOP_PINGPONG})
	return out


# How a blend space's animations go on, by its Sync Mode and its Blend Mode (packages/animator/blend_times.purr). Before Godot 4.7
# one without Sync also keeps those going that it's between, Discrete starts one where the last would be by now, and of two
# shown as much the first's time is the state's
static func _bake_sync(d: Dictionary, m: Dictionary, space: AnimationNode, sname: String) -> void:
	var old: bool = space.get("sync_mode") == null
	var mode := _sync_of(space)
	var jumps := int(space.get("blend_mode"))
	var under: Array = m.children.map(func(c: Dictionary) -> Dictionary: return d.motions[c.motion] if c.motion >= 0 else {})
	if mode >= CYCLIC_MUTABLE and under.any(func(one: Dictionary) -> bool: return one.has("children")):
		d.faults.append([UNPLAYED, "The %s `%s` of `%s` has a blend space as a point, which Godot can't play in a Cyclic Sync Mode. Set its Sync Mode to Independent." % [
			space.get_class().trim_prefix("AnimationNode"), sname, d.node]])
		return
	var own := under.any(func(one: Dictionary) -> bool: return one.has("goes") or one.has("cycle"))   # One that goes on by itself has its time in this one's
	if jumps != INTERPOLATED:
		m["kind"] = "Nearest"
		d["clocks"] = true
	if m.children.size() == 1 and not own:
		return
	var all := _points(space, sname, d.player)
	var alike := all.all(func(one: Dictionary) -> bool: return is_equal_approx(one.length, all[0].length) and one.loop == all[0].loop)
	if mode == CYCLIC_CONSTANT:
		var length: float = space.get("cyclic_length") * (2.0 if all.any(func(one: Dictionary) -> bool: return one.back) else 1.0)
		if alike and not all.is_empty() and is_equal_approx(length, all[0].length):
			return
		m["cycle"] = length if length > 0.0 else 1000000000.0   # Stands still
	elif mode == CYCLIC_MUTABLE or (mode == INDEPENDENT and not own and jumps != CARRY):
		if alike:
			return
	if mode == NO_SYNC or (mode == INDEPENDENT and (own or not alike or jumps == CARRY)):
		m["goes"] = "All" if mode == INDEPENDENT else "Between" if old and jumps == INTERPOLATED else "Shown"
		if jumps == CARRY:
			m["carries"] = "Place"
		elif jumps == DISCRETE and old:
			m["carries"] = "Seconds"
	m["reads"] = "First" if old else "Last"
	d["clocks"] = true


## What to say of a node's transitions Godot never takes by itself, and that a condition says were meant to be taken
static func never_taken(node: Node) -> Array[String]:
	var said: Array[String] = []
	var tree := _tree_of(node)
	var sm := _find_state_machine(tree.tree_root) if tree != null else null
	for i in (sm.get_transition_count() if sm != null else 0):
		var tr := sm.get_transition(i)
		if tr.advance_mode == AnimationNodeStateMachineTransition.ADVANCE_MODE_ENABLED and (str(tr.advance_condition) != "" or tr.advance_expression.strip_edges() != ""):
			said.append("The transition from %s to %s of `%s`'s AnimationTree has a condition and is never taken: its Advance Mode is Enabled, which Godot takes only when code calls travel(). Set its Advance Mode to Auto." % [
				sm.get_transition_from(i), sm.get_transition_to(i), node.name])
	return said


# Blend Parameters as {state: [its parameter for X, for Y]}: a Dictionary's, `"Move": "Speed"` or `"Move": "X,Y"` or a list,
# and C#'s list of `Move=Speed`
static func _blend_parameters(given: Variant) -> Dictionary:
	var all := {}
	if given is Dictionary:
		all = given
	elif given is PackedStringArray or given is Array:
		for entry in given:
			var s := str(entry)
			if s.find("=") > 0:
				all[s.get_slice("=", 0).strip_edges()] = s.substr(s.find("=") + 1)
	var out := {}
	for state in all:
		var names := []
		for one in (all[state] if all[state] is Array or all[state] is PackedStringArray else str(all[state]).split(",", false)):
			if str(one).strip_edges() != "":
				names.append(str(one).strip_edges())
		out[str(state)] = names
	return out


# The motion of a state, or of a blend space's point, `sname` its name: its place among the controller's
static func _bake_motion(d: Dictionary, anim_node: AnimationNode, sname: String) -> int:
	if anim_node is AnimationNodeBlendSpace1D or anim_node is AnimationNodeBlendSpace2D:
		return _bake_blend(d, anim_node, sname)
	if not (anim_node is AnimationNodeAnimation):
		d.faults.append([UNPLAYED, "The state `%s` of `%s`'s AnimationTree is %s, which the match doesn't play. Make it an Animation, a BlendSpace1D or a BlendSpace2D." % [
			sname, d.node, "an " + anim_node.get_class() if anim_node != null else "empty"]])
		return -1
	var anim_name := _animation_of(anim_node, sname)
	var how := _how(anim_node)
	var called := anim_name + how
	if not d.clip_of.has(called):
		var anim := _lookup_animation(d.player, anim_name)
		if anim == null:
			d.faults.append([UNPLAYED, ("The state `%s` of `%s`'s AnimationTree plays the animation `%s`, which its AnimationPlayer doesn't have. " + \
				"Choose one of its animations, or add it to the AnimationPlayer.") % [sname, d.node, anim_name] if d.player != null else \
				"The AnimationTree of `%s` has no AnimationPlayer to play `%s` with. Set its Anim Player." % [d.node, anim_name]])
			return -1
		d.clip_of[called] = _bake_clip(d, anim, anim_name, called, anim_node)
	d.motions.append({"clip": d.clip_of[called]})
	return d.motions.size() - 1


static func _bake_blend(d: Dictionary, space: AnimationNode, sname: String) -> int:
	var flat := space is AnimationNodeBlendSpace2D
	var kind := "BlendSpace2D" if flat else "BlendSpace1D"
	var names: Array = d.blend.get(sname, [] if flat else [sname])
	if names.is_empty() or (flat and names.size() < 2):
		d.faults.append([UNPLAYED, "The %s `%s` of `%s` blends by %s the match doesn't know. Name %s in %s, like `\"%s\": \"%s\"`." % [
			kind, sname, d.node, "two parameters" if flat else "a parameter", "both" if flat else "it", BLEND_PARAMETERS, sname,
			"move_x,move_y" if flat else "speed"]])
		return -1
	var count: int = space.call("get_blend_point_count")
	var children := []
	var places := PackedVector2Array()
	for i in count:
		var at: Variant = space.call("get_blend_point_position", i)
		var place := at as Vector2 if at is Vector2 else Vector2(float(at), 0)
		places.append(place)
		children.append({"motion": _bake_motion(d, space.call("get_blend_point_node", i), "%s_%d" % [sname, i]), "position": [place.x, place.y]})
	var m := {"kind": "Triangles2D" if flat else "Blend1D", "parameterX": _parameter(d, names[0], "Float"), "children": children}
	if flat:
		m["parameterY"] = _parameter(d, names[1], "Float")
	if flat and int(space.get("blend_mode")) == INTERPOLATED:
		var triangles := []
		if space.get("auto_triangles"):   # Godot makes its own a frame after it's loaded, as here
			triangles.assign(Geometry2D.triangulate_delaunay(places))
		else:
			for t: int in space.call("get_triangle_count"):
				for corner in 3:
					triangles.append(int(space.call("get_triangle_point", t, corner)))
		# Its ends far around the points, and as far on both axes: Godot takes the nearest point of the triangles to where
		# its parameters are, however far, measured the same along both
		var around := Rect2(places[0], Vector2.ZERO) if count > 0 else Rect2()
		for p in places:
			around = around.expand(p)
		var middle := around.get_center()
		var far := Vector2.ONE * maxf(maxf(around.size.x, around.size.y), 0.001) * 16.0
		m["plane"] = {"low": [middle.x - far.x, middle.y - far.y], "high": [middle.x + far.x, middle.y + far.y], "triangles": triangles}
	if count == 0 or (m.has("plane") and m.plane.triangles.is_empty()):
		d.faults.append([UNPLAYED, "The %s `%s` of `%s` has %s. Add %s in the AnimationTree." % [kind, sname, d.node,
			"no triangle to blend in" if m.has("plane") else "no points", "at least three points that aren't on one line" if m.has("plane") else "one"]])
		return -1
	_bake_sync(d, m, space, sname)
	d.motions.append(m)
	return d.motions.size() - 1


# The animation a node plays: with none chosen, its own name's
static func _animation_of(node: AnimationNodeAnimation, called: String) -> String:
	return called if str(node.animation) == "" else str(node.animation)


# What a node says of how it plays its animation, as text: "" where it plays it as it is
static func _how(node: AnimationNodeAnimation) -> String:
	var said := "" if node.play_mode == AnimationNodeAnimation.PLAY_MODE_FORWARD else " backward"
	if node.use_custom_timeline:
		said += " timeline %s %s %s %s" % [node.timeline_length, node.start_offset, node.stretch_time_scale, node.loop_mode]
	return said


# When a node plays which part of its animation, from the clip's start to its end: [from, to, the animation's time at each] a
# piece, as AnimationNodeAnimation has it. The clip is as long as its timeline, and there and back where that's Ping-Pong
static func _pieces(node: AnimationNodeAnimation, anim: Animation) -> Array:
	var length := maxf(float(anim.length), 0.001)
	var custom := node.use_custom_timeline
	var timeline := maxf(node.timeline_length, 0.001) if custom else length
	var speed := length / timeline if custom and node.stretch_time_scale else 1.0
	var offset := node.start_offset if custom else 0.0
	var loop := node.loop_mode if custom else anim.loop_mode
	var pieces := []
	var from := offset * speed
	var to := (timeline + offset) * speed
	var cuts := [from]   # where the animation comes to one of its ends
	for k in range(floori(from / length) + 1, ceili(to / length)):
		if loop != Animation.LOOP_NONE or k == 0 or k == 1:
			cuts.append(k * length)
	cuts.append(to)
	for i in cuts.size() - 1:
		var a: float = cuts[i]
		var b: float = cuts[i + 1]
		if b - a < 0.000001:
			continue
		var turn := floori((a + b) * 0.5 / length)
		var at := [a - turn * length, b - turn * length]
		if loop == Animation.LOOP_NONE:
			at = [clampf(a, 0.0, length), clampf(b, 0.0, length)]
		elif loop == Animation.LOOP_PINGPONG and turn % 2 != 0:
			at = [length - at[0], length - at[1]]
		if node.play_mode == AnimationNodeAnimation.PLAY_MODE_BACKWARD:
			at = [length - at[0], length - at[1]]
		pieces.append([a / speed - offset, b / speed - offset, at[0], at[1]])
	pieces[0][0] = 0.0
	pieces[-1][1] = timeline
	if loop == Animation.LOOP_PINGPONG:
		for i in range(pieces.size() - 1, -1, -1):
			var there: Array = pieces[i]
			pieces.append([2.0 * timeline - there[1], 2.0 * timeline - there[0], there[3], there[2]])
	return pieces


# The animation's time at one of the clip's, in the piece that is played then
static func _time_in(piece: Array, time: float) -> float:
	return remap(clampf(time, piece[0], piece[1]), piece[0], piece[1], piece[2], piece[3])


static func _piece_at(pieces: Array, time: float) -> Array:
	for piece: Array in pieces:
		if time < piece[1]:
			return piece
	return pieces[-1]


# The clip's row among the bake's, by its name
static func _bake_clip(d: Dictionary, anim: Animation, anim_name: String, called: String, node: AnimationNodeAnimation) -> String:
	var row := "C_%s_%s_%d" % [d.id, _sanitize_ident(anim_name), d.clips.size()]
	var pieces := _pieces(node, anim)
	var length: float = pieces[-1][1]
	var loops := (node.loop_mode if node.use_custom_timeline else anim.loop_mode) != Animation.LOOP_NONE
	d.plays.append({"row": row, "animation": anim_name, "pieces": pieces})
	var clip := {"name": row, "called": called, "length": length, "loop": loops, "events": _extract_clip_events(anim, pieces, loops)}
	clip.merge(_sample_clip(anim, pieces, d.bones, _moves_2d(d, anim, anim_name) if d.flat else _moves_3d(anim, d, d.root), d.root))
	if clip.has("bytes"):
		clip["file"] = "clips/%s.clip" % row
	d.clips.append(clip)
	return row


static func _find_skeleton(node: Node) -> Skeleton3D:
	if node is Skeleton3D:
		return node as Skeleton3D
	for child in node.get_children():
		var found := _find_skeleton(child)
		if found != null:
			return found
	return null


# Where the skeleton is under the animator's node, which the match's IK goals are put in the bones' space by: a
# controller's rigPosition, rigRotation and rigScale, {} where they're one place
static func _rig_of(node: Node3D, skeleton: Skeleton3D) -> Dictionary:
	var at := Transform3D.IDENTITY
	var up: Node = skeleton
	while up != node and up != null:
		if up is Node3D:
			at = (up as Node3D).transform * at
		up = up.get_parent()
	if node is CollisionObject3D:   # (on_bone has a node with a body so too: it has no size in the match)
		at = Transform3D(Basis.from_scale(_size_of(null, node)), Vector3.ZERO) * at
	if at.is_equal_approx(Transform3D.IDENTITY):
		return {}
	var turn := at.basis.get_rotation_quaternion().normalized()
	var size := at.basis.get_scale()
	return {"rigPosition": [at.origin.x, at.origin.y, at.origin.z], "rigRotation": [turn.x, turn.y, turn.z, turn.w], "rigScale": [size.x, size.y, size.z]}


# Unity's HumanBodyBones, which packages/animator has a humanoid's bones by, as Godot's SkeletonProfileHumanoid names them
const HUMAN: Array[String] = ["Hips", "LeftUpperLeg", "RightUpperLeg", "LeftLowerLeg", "RightLowerLeg", "LeftFoot", "RightFoot", "Spine", "Chest",
	"Neck", "Head", "LeftShoulder", "RightShoulder", "LeftUpperArm", "RightUpperArm", "LeftLowerArm", "RightLowerArm", "LeftHand", "RightHand",
	"LeftToes", "RightToes", "LeftEye", "RightEye"]
const UPPER_CHEST := 54


# A humanoid's bones for the match's IK, by the names a retargeted model has, and where it faces, from its left and its
# right: a controller's `human` and `forward`. {} for a skeleton with none of the names
static func _human_of(bones: Array, skeleton: Skeleton3D) -> Dictionary:
	var row_of := {}
	for i in bones.size():
		row_of[bones[i].name] = i
	if not HUMAN.any(func(name: String) -> bool: return row_of.has(name)):
		return {}
	var human := []
	human.resize(UPPER_CHEST + 1)
	human.fill(-1)
	for i in HUMAN.size():
		human[i] = row_of.get(HUMAN[i], -1)
	human[UPPER_CHEST] = row_of.get("UpperChest", -1)
	var is_ := {"human": human}
	for part: String in ["UpperLeg", "UpperArm", "Shoulder", "Eye"]:
		if not row_of.has("Left" + part) or not row_of.has("Right" + part):
			continue
		var across := _at_rest(skeleton, "Left" + part) - _at_rest(skeleton, "Right" + part)
		var up := _at_rest(skeleton, "Head") - _at_rest(skeleton, "Hips") if row_of.has("Head") and row_of.has("Hips") else Vector3.UP
		var faces := across.cross(up).normalized()
		if faces != Vector3.ZERO:
			is_["forward"] = [faces.x, faces.y, faces.z]
			break
	return is_


static func _at_rest(skeleton: Skeleton3D, bone: String) -> Vector3:
	return skeleton.get_bone_global_rest(skeleton.find_bone(bone)).origin


# The skeleton's bones at rest, each after its parent
static func _extract_skeleton(skel: Skeleton3D) -> Array:
	var bones := []
	if skel == null:
		return bones
	var place := {}   # the skeleton's bone: its own among these
	var remaining := range(skel.get_bone_count())
	while not remaining.is_empty():
		var later := []
		for si: int in remaining:
			var sp := skel.get_bone_parent(si)
			if sp >= 0 and not place.has(sp):
				later.append(si)
				continue
			place[si] = bones.size()
			var rest := skel.get_bone_rest(si)
			var turn := rest.basis.get_rotation_quaternion().normalized()
			var size := rest.basis.get_scale()
			bones.append({"name": skel.get_bone_name(si), "parent": int(place[sp]) if sp >= 0 else -1,
				"position": [rest.origin.x, rest.origin.y, rest.origin.z], "rotation": [turn.x, turn.y, turn.z, turn.w],
				"scale": [size.x, size.y, size.z]})
		if later.size() == remaining.size():
			break
		remaining = later
	return bones


# The bones no animation moves, by name: those that are off, or all of them with Show Rest Only
static func _still_bones(skeleton: Skeleton3D) -> Array:
	var bones := range(skeleton.get_bone_count()) if skeleton != null else []
	return bones.filter(func(i: int) -> bool: return skeleton.show_rest_only or not skeleton.is_bone_enabled(i)).map(func(i: int) -> String: return skeleton.get_bone_name(i))


# What the AnimationTree's Root Motion Track says: {path, above (where that bone's or node's parent is, in the object), rest
# (where it is under that, where a clip doesn't say), far (what its positions are taken by, _moves_3d)}. {} for none. As in Godot, that track moves no bone: it's what the object goes by
static func _root_motion(d: Dictionary, node: Node, tree: AnimationTree, skeleton: Skeleton3D) -> Dictionary:
	var path := tree.root_motion_track
	if path.is_empty():
		return {}
	var above := Transform3D.IDENTITY
	var rest := Transform3D.IDENTITY
	var at: Node = skeleton
	if path.get_subname_count() > 0:
		if not d.bone_of.has(str(path.get_subname(0))):
			d.faults.append([UNPLAYED, "The Root Motion Track of `%s`'s AnimationTree is of `%s`, a bone its Skeleton3D doesn't have. Choose one of its bones." % [
				d.node, path.get_subname(0)]])
			return {}
		var bone := skeleton.find_bone(str(path.get_subname(0)))
		rest = skeleton.get_bone_rest(bone)
		if skeleton.get_bone_parent(bone) >= 0:   # its parents as they rest, which a root's do
			above = skeleton.get_bone_global_rest(skeleton.get_bone_parent(bone))
	else:
		var base := d.player.get_node_or_null(d.player.root_node) as Node if d.player != null else null
		at = base.get_node_or_null(path) if base != null else null
		if at is Node3D:
			rest = (at as Node3D).transform
		at = at.get_parent() if at != null and at != node else null
	while at != null and at != node:
		if at is Node3D:
			above = (at as Node3D).transform * above
		at = at.get_parent()
	return {"path": path, "above": above, "rest": rest.orthonormalized(), "far": d.motion_scale if path.get_subname_count() > 0 else 1.0}


# How a character's node walks by root motion: as far as a capsule in its shape goes, over the floors it may stand on. ""
# for any other node, which moves as its body or its place does
static func _walks(node: Node) -> String:
	var body := node as CharacterBody3D
	if body == null:
		return ""
	var fields := PackedStringArray(["slopeLimit = %s" % _fmt_float(rad_to_deg(body.floor_max_angle)), PurrLowerLayers.character(body.collision_mask)])
	for child in body.get_children():
		var held := child as CollisionShape3D
		if held == null or held.disabled or held.shape == null:
			continue
		var size := held.transform.basis.get_scale().abs()
		var radius := 0.0
		var height := 0.0
		if held.shape is CapsuleShape3D or held.shape is CylinderShape3D:
			radius = float(held.shape.get("radius")) * maxf(size.x, size.z)
			height = float(held.shape.get("height")) * size.y
		elif held.shape is SphereShape3D:
			radius = (held.shape as SphereShape3D).radius * maxf(size.x, maxf(size.y, size.z))
		elif held.shape is BoxShape3D:
			var box := (held.shape as BoxShape3D).size * size
			radius = minf(box.x, box.z) * 0.5
			height = box.y
		else:
			continue
		var at := held.position
		fields.append_array(["radius = %s" % _fmt_float(radius), "height = %s" % _fmt_float(maxf(height, radius * 2.0)),
			"offset = " + _fmt_vector(at)])
		break
	return ", ".join(fields)


# What a 2D rig has for bones, as Godot has two kinds: every Bone2D under the animator's object, and every other Node2D the
# played animations place (a limb that's a Sprite2D), each with the Node2Ds above it up to the object. Named by their
# paths from it, as the runner finds them. Into `d`: bones, bone_of ({node: its place among them})
static func _rig_2d(d: Dictionary, object: Node2D, sm: AnimationNodeStateMachine) -> void:
	d["bones"] = []
	d["base"] = d.player.get_node_or_null(d.player.root_node) as Node if d.player != null else null
	var moved := {}
	for anim: Animation in _played(sm, d.player):
		for t in anim.get_track_count():
			var node := _placed_by(anim, t, d.base)
			if node != null and _off_rig(object, node) == "":
				moved[node] = true
	_add_bones_2d(d, object, object, moved, -1)


static func _add_bones_2d(d: Dictionary, object: Node2D, node: Node2D, moved: Dictionary, parent: int) -> void:
	for child in node.get_children():
		if not child is Node2D or (child as Node2D).top_level or not (child is Bone2D or moved.has(child) or _any_under(child, moved)):
			continue
		var n := child as Node2D
		if n.skew != 0.0:
			_fault_once(d, "`%s`, which the animations of `%s` move, has a Skew, and the match has none. Set its Transform > Skew to 0, and turn or scale it instead." % [
				object.get_path_to(n), d.node])
		d.bone_of[n] = d.bones.size()
		d.bones.append({"name": str(object.get_path_to(n)), "parent": parent, "position": [n.position.x, n.position.y, 0.0],
			"rotation": [0.0, 0.0, sin(n.rotation * 0.5), cos(n.rotation * 0.5)], "scale": [n.scale.x, n.scale.y, 1.0]})
		_add_bones_2d(d, object, n, moved, d.bones.size() - 1)


static func _any_under(node: Node, moved: Dictionary) -> bool:
	return node.get_children().any(func(c: Node) -> bool: return c is Node2D and not (c as Node2D).top_level and (c is Bone2D or moved.has(c) or _any_under(c, moved)))


# The animations its states play, as _bake_motion takes them
static func _played(sm: AnimationNodeStateMachine, player: AnimationPlayer) -> Array:
	var out := []
	if sm == null:
		return out
	for sname in _collect_state_names(sm):
		_add_played(out, sm.get_node(sname), sname, player)
	return out


static func _add_played(out: Array, node: AnimationNode, sname: String, player: AnimationPlayer) -> void:
	if node is AnimationNodeBlendSpace1D or node is AnimationNodeBlendSpace2D:
		for i: int in node.call("get_blend_point_count"):
			_add_played(out, node.call("get_blend_point_node", i), "%s_%d" % [sname, i], player)
	elif node is AnimationNodeAnimation:
		var name_ := str((node as AnimationNodeAnimation).animation)
		var anim := _lookup_animation(player, name_ if name_ != "" else sname)
		if anim != null and not anim in out:
			out.append(anim)


const PLACES_2D := ["position", "rotation", "rotation_degrees", "scale", "skew", "transform", "global_position", "global_rotation",
	"global_rotation_degrees", "global_scale", "global_skew", "global_transform"]


# The Node2D a track of an animation places, null for a track of anything else
static func _placed_by(anim: Animation, t: int, base: Node) -> Node2D:
	var path := anim.track_get_path(t)
	if base == null or not anim.track_is_enabled(t) or not anim.track_get_type(t) in [Animation.TYPE_VALUE, Animation.TYPE_BEZIER] \
			or path.get_subname_count() == 0 or not str(path.get_subname(0)) in PLACES_2D:
		return null
	return base.get_node_or_null(NodePath(str(path.get_concatenated_names()))) as Node2D


# Why a node an animation places is none of the rig's, "" where it is one
static func _off_rig(object: Node2D, node: Node2D) -> String:
	if node == object:
		return "is what the match places itself. Move a node under it instead, or move it in simulated code"
	if not object.is_ancestor_of(node):
		return "isn't under it. Put it there, or take its tracks out"
	var at: Node = node
	while at != object:
		if not at is Node2D:
			return "is under `%s`, a %s, which breaks its place off from what's above it. Make that a Node2D" % [object.get_path_to(at), at.get_class()]
		if (at as Node2D).top_level:
			return "%s Top Level on, which breaks its place off from what's above it. Turn it off" % ("has" if at == node else "is under `%s`, which has" % object.get_path_to(at))
		at = at.get_parent()
	return ""


static func _fault_once(d: Dictionary, said: String) -> void:
	if not d.faults.any(func(f: Array) -> bool: return f[1] == said):
		d.faults.append([UNPLAYED, said])


# The bones an animation moves in 2D: {bone: how it's placed at a time (_moves_3d)}, from its tracks of a node's position,
# rotation and scale, whole or an axis at a time
static func _moves_2d(d: Dictionary, anim: Animation, anim_name: String) -> Dictionary:
	var by := {}   # bone: {what it sets: its track}
	for t in anim.get_track_count():
		var node := _placed_by(anim, t, d.base)
		if node == null:
			continue
		var path := anim.track_get_path(t)
		var what := str(path.get_concatenated_subnames())
		var why := "" if d.bone_of.has(node) else _off_rig(d.object, node)
		if why == "" and (what.begins_with("skew") or what.begins_with("transform") or what.begins_with("global")):
			why = "has no `%s` in the match. Key its `position`, `rotation` and `scale` instead" % what
		if why != "":
			_fault_once(d, "The animation `%s` of `%s` moves `%s`, which %s." % [anim_name, d.node, path, why])
			continue
		by.get_or_add(d.bone_of[node], {})[what] = t
	var out := {}
	for bi: int in by:
		var tracks: Dictionary = by[bi]
		var rest: Dictionary = d.bones[bi]
		var turned := 2.0 * atan2(rest.rotation[2], rest.rotation[3])
		out[bi] = func(time: float) -> Array:
			var at: Vector2 = _value(anim, tracks, "position", time, Vector2(rest.position[0], rest.position[1]))
			var size: Vector2 = _value(anim, tracks, "scale", time, Vector2(rest.scale[0], rest.scale[1]))
			var angle: float = _value(anim, tracks, "rotation", time, deg_to_rad(_value(anim, tracks, "rotation_degrees", time, rad_to_deg(turned))))
			return [Vector3(at.x, at.y, 0.0), Quaternion(0.0, 0.0, sin(angle * 0.5), cos(angle * 0.5)), Vector3(size.x, size.y, 1.0)]
	return out


# What an animation's tracks have a node's property at, `rest` where none has it
static func _value(anim: Animation, tracks: Dictionary, what: String, time: float, rest: Variant) -> Variant:
	var out: Variant = rest
	if tracks.has(what):
		out = anim.bezier_track_interpolate(tracks[what], time) if anim.track_get_type(tracks[what]) == Animation.TYPE_BEZIER else anim.value_track_interpolate(tracks[what], time)
	if rest is Vector2:
		for axis: String in ["x", "y"]:
			if tracks.has(what + ":" + axis):
				out[axis] = _value(anim, tracks, what + ":" + axis, time, 0.0)
	return out


## The bone a body goes with, by the BoneAttachment3D it's under, or in 2D by the nearest bone it is or is under: {animator (the
## path of the node whose PurrAnimator plays that bone), on (Animator.OnBone's fields but `animated`)}. `carrier`: what carries it
## (PurrLowerCarried.above), which has it where that's nearer. {} for a body under none, or one of a skeleton the match
## doesn't play
static func on_bone(root: Node, body: Node, carrier: Node = null) -> Dictionary:
	if body is Node2D:
		return _on_bone_2d(root, body as Node2D, carrier)
	var on := _held_by(root, body, carrier) if body is CollisionObject3D else {}
	if on.is_empty():
		return {}
	var model: Transform3D = on.model
	if on.object is CollisionObject3D:   # an object with a body has no size in the match
		model = Transform3D(Basis.from_scale(_size_of(root, on.object)), Vector3.ZERO) * model
	return _loose(root, on, {"animator": str(root.get_path_to(on.object)), "on": "bone = %d, shape = Animator.BoneShape.Body, %s, center = %s, axis = %s" % [
		on.bone, _fmt_model(model), _fmt_vector(on.held.origin), _fmt_turn(on.held.basis.get_rotation_quaternion().normalized())]})


## The bone a node with no body goes with, by the BoneAttachment3D it's under: {animator (as above), above (the path of the
## node its entity is under: the nearest simulated one, `parent`, or the animator's), on (Animator.Posed's fields but
## `animated` and `above`), kept (Animator.Kept's, "" for a node that is the bone)}. {} for one under none, or
## under a simulated node that is on the bone itself
static func posed(root: Node, node: Node, parent: String) -> Dictionary:
	var up: Node = root.get_node_or_null(parent) if parent != "" else null
	if node is Node2D:
		return _posed_2d(root, node as Node2D, up)
	var on := _held_by(root, node, up)
	if on.is_empty():
		return {}
	var object: Node3D = on.object
	var above: Node3D = up if up is Node3D and (up == object or object.is_ancestor_of(up)) else object
	var model := _in_scene(root, above).affine_inverse() * _in_scene(root, on.skeleton)
	return _loose(root, on, {"animator": str(root.get_path_to(object)), "above": str(root.get_path_to(above)), "on": "bone = %d, %s" % [on.bone, _fmt_model(model)],
		"kept": "" if node is BoneAttachment3D else "center = %s, axis = %s, size = %s" % [_fmt_vector(on.held.origin), _fmt_turn(on.held.basis.get_rotation_quaternion().normalized()), _fmt_vector(on.held.basis.get_scale())]})


# `d` of what's on the bone `on`, with `loose` where Top Level keeps that bone from going with the animator's object in Godot:
# the path of the node that has it on
static func _loose(root: Node, on: Dictionary, d: Dictionary) -> Dictionary:
	var at: Node = on.from
	while at != on.object:
		if at.get("top_level"):
			d["loose"] = str(root.get_path_to(at))
			return d
		at = at.get_parent()
	return d


## Whether what the runner shows of a described node is the pose's to place: a 2D one on a bone, which its own parents have in
## place as the bones move (in 3D that's told by its BoneAttachment3D), or a body carried by one (PurrLowerCarried.settle)
static func places(n: Dictionary) -> bool:
	return n.get("flat", false) and (n.has("bone") or n.has("posed") or n.get("rigid", false))


static func _on_bone_2d(root: Node, body: Node2D, carrier: Node) -> Dictionary:
	var on := _held_by_2d(root, body, carrier)
	if on.is_empty():
		return {}
	var held: Transform2D = on.held
	# An object with a body has no size in the match
	var size: Vector2 = PurrBuild2D.place_of(root, on.object).scale if on.object is CollisionObject2D else Vector2.ONE
	return {"animator": str(root.get_path_to(on.object)), "on": "bone = %d, shape = Animator.BoneShape.Body, scale = %s, center = %s, axis = %s" % [
		on.bone, _fmt_vector(Vector3(size.x, size.y, 1.0)), _fmt_vector(Vector3(held.origin.x, held.origin.y, 0.0)), _fmt_turn(Quaternion(Vector3.BACK, held.get_rotation()))]}


# ...where every Node2D between a bone and the animator's object is a bone too: `up`, the simulated node it's under, is one or
# is the object
static func _posed_2d(root: Node, node: Node2D, up: Node) -> Dictionary:
	var on := _held_by_2d(root, node, up)
	if on.is_empty():
		return {}
	var under: int = on.at.get(up, -1)
	var held: Transform2D = on.held
	var size := held.get_scale()
	return {"animator": str(root.get_path_to(on.object)), "above": str(root.get_path_to(up if under >= 0 else on.object)),
		"on": "bone = %d, under = %d" % [on.bone, under],
		"kept": "" if on.at.has(node) else "center = %s, axis = %s, size = %s" % [_fmt_vector(Vector3(held.origin.x, held.origin.y, 0.0)),
			_fmt_turn(Quaternion(Vector3.BACK, held.get_rotation())), _fmt_vector(Vector3(size.x, size.y, 1.0))]}


## Whether a 2D node is a bone the match plays
static func is_bone_2d(root: Node, node: Node2D) -> bool:
	return _held_by_2d(root, node, null).get("at", {}).has(node)


# The 2D bone a node is or is held on: {object (whose PurrAnimator plays it), at ({bone's node: its number}), bone, held (the
# node in the bone's frame)}. {} with none, or where `under`, a node above it, is as near
static func _held_by_2d(root: Node, node: Node2D, under: Node) -> Dictionary:
	var object: Node = node if node != root else null
	while object != null and object != root:
		object = object.get_parent()
		var purr_anim := _find_purr_animator(object) if object is Node2D else null
		if purr_anim == null:
			continue
		var tree := _find_animation_tree(object, purr_anim)
		var d := {"player": _find_animation_player(object, tree), "bone_of": {}, "faults": [], "node": ""}
		_rig_2d(d, object as Node2D, _find_state_machine(tree.tree_root) if tree != null else null)
		var held := Transform2D.IDENTITY
		var at: Node = node
		while at != object and at is Node2D and at != under:
			if d.bone_of.has(at):
				return {"object": object, "at": d.bone_of, "bone": d.bone_of[at], "held": held}
			if (at as Node2D).top_level:
				return {}
			held = (at as Node2D).transform * held
			at = at.get_parent()
		if at != object:
			return {}
	return {}


static func _in_scene(root: Node, node: Node3D) -> Transform3D:
	var t := node.transform
	var at := node.get_parent() if node != root else null
	while at is Node3D:
		t = (at as Node3D).transform * t
		at = at.get_parent() if at != root else null
	return t


# The bone a node is held on: {object (whose PurrAnimator plays it), skeleton, model (the skeleton on the object), bone, from
# (what the bone goes along with in Godot: the BoneAttachment3D, or the skeleton for one with an external skeleton, which is put
# on its bone wherever it is), held (the node in the bone's frame)}. {} with none, or where `under`, a node above it, is nearer
# than the BoneAttachment3D
static func _held_by(root: Node, body: Node, under: Node) -> Dictionary:
	var itself := body is BoneAttachment3D   # which is where its bone is
	if not body is Node3D or (body as Node3D).top_level and not itself:
		return {}
	var held := Transform3D.IDENTITY if itself else (body as Node3D).transform
	var at: Node = body if itself else body.get_parent() if body != root else null
	while at != null and not at is BoneAttachment3D:
		if at == under or not at is Node3D or (at as Node3D).top_level:   # (Godot's own chain of places is broken there)
			return {}
		held = (at as Node3D).transform * held
		at = at.get_parent() if at != root else null
	var attached := at as BoneAttachment3D
	if attached == null or attached.get_override_pose():   # (which moves its bone, not the other way)
		return {}
	if attached == under and not itself and not body is CollisionObject3D:   # its entity is on the bone, and the node's goes with that
		return {}
	var skeleton := attached.get_node_or_null(attached.get_external_skeleton()) as Skeleton3D if attached.get_use_external_skeleton() else attached.get_parent() as Skeleton3D
	if skeleton == null:
		return {}
	var model := Transform3D.IDENTITY   # the skeleton on the object
	var object: Node = skeleton
	while object != null and _find_purr_animator(object) == null:
		if object is Node3D:
			model = (object as Node3D).transform * model
		object = object.get_parent() if object != root else null
	if object == null or _find_skeleton(object) != skeleton:
		return {}
	var bone := -1
	var bones := _extract_skeleton(skeleton)
	for i in bones.size():
		if bones[i].name == attached.bone_name:
			bone = i
	if bone < 0:
		return {}
	return {"object": object, "skeleton": skeleton, "model": model, "bone": bone, "from": skeleton if attached.get_use_external_skeleton() else attached, "held": held}


static func _fmt_model(model: Transform3D) -> String:
	return "at = %s, turn = %s, scale = %s" % [_fmt_vector(model.origin), _fmt_turn(model.basis.get_rotation_quaternion().normalized()),
		_fmt_vector(model.basis.get_scale())]


static func _size_of(root: Node, node: Node3D) -> Vector3:
	var size := node.transform.basis.get_scale()
	while node != root and not node.top_level and node.get_parent() is Node3D:   # (as PurrBuild._world_of)
		node = node.get_parent()
		size *= node.transform.basis.get_scale()
	return size


static func _fmt_vector(v: Vector3) -> String:
	return "float3(%s, %s, %s)" % [_fmt_float(v.x), _fmt_float(v.y), _fmt_float(v.z)]


static func _fmt_turn(q: Quaternion) -> String:
	return "quaternion(%s, %s, %s, %s)" % [_fmt_float(q.x), _fmt_float(q.y), _fmt_float(q.z), _fmt_float(q.w)]


# The bones an animation moves in 3D: {bone: how it's placed at a time, a Callable that gives [position, rotation, scale]}, as it
# rests where no track says. The root motion's track moves no bone, and none moves one that's off. Godot takes the positions of
# the bones' tracks by the skeleton's Motion Scale
static func _moves_3d(anim: Animation, d: Dictionary, root: Dictionary) -> Dictionary:
	var bones: Array = d.bones
	var bone_of: Dictionary = d.bone_of
	var far: float = d.motion_scale
	var by := {}   # bone: {type: track}
	for t in anim.get_track_count():
		var path := anim.track_get_path(t)
		var type := anim.track_get_type(t)
		if anim.track_is_enabled(t) and type in [Animation.TYPE_POSITION_3D, Animation.TYPE_ROTATION_3D, Animation.TYPE_SCALE_3D] and path.get_subname_count() > 0 \
				and bone_of.has(str(path.get_subname(0))) and not d.still.has(str(path.get_subname(0))) and (root.is_empty() or path != root.path):
			by.get_or_add(bone_of[str(path.get_subname(0))], {})[type] = t
	var out := {}
	for bi: int in by:
		var tracks: Dictionary = by[bi]
		var rest: Dictionary = bones[bi]
		out[bi] = func(time: float) -> Array:
			return [anim.position_track_interpolate(tracks[Animation.TYPE_POSITION_3D], time) * far if tracks.has(Animation.TYPE_POSITION_3D) \
					else Vector3(rest.position[0], rest.position[1], rest.position[2]),
				anim.rotation_track_interpolate(tracks[Animation.TYPE_ROTATION_3D], time).normalized() if tracks.has(Animation.TYPE_ROTATION_3D) \
					else Quaternion(rest.rotation[0], rest.rotation[1], rest.rotation[2], rest.rotation[3]),
				anim.scale_track_interpolate(tracks[Animation.TYPE_SCALE_3D], time) if tracks.has(Animation.TYPE_SCALE_3D) \
					else Vector3(rest.scale[0], rest.scale[1], rest.scale[2])]
	return out


# {frames, tracks, trackOf, rooted, bytes}: the poses of the bones the animation moves and how far its root motion goes
# from its start, evenly spaced from its start to its end, 60 a second or more. {} where it moves nothing
static func _sample_clip(anim: Animation, pieces: Array, bones: Array, moves: Dictionary, root: Dictionary) -> Dictionary:
	var length: float = pieces[-1][1]
	var goes := {}   # the root motion's, type: track
	for t in anim.get_track_count():
		if anim.track_is_enabled(t) and not root.is_empty() and anim.track_get_path(t) == root.path and anim.track_get_type(t) in [Animation.TYPE_POSITION_3D, Animation.TYPE_ROTATION_3D]:
			goes[anim.track_get_type(t)] = t
	var track_of := []
	var moved := []
	for bi in bones.size():
		track_of.append(moved.size() if moves.has(bi) else -1)
		if moves.has(bi):
			moved.append(bi)
	if moved.is_empty() and goes.is_empty():
		return {}

	var rate := maxf(60.0, 1.0 / float(anim.step)) if float(anim.step) > 0.0001 else 60.0
	var frames := maxi(2, ceili(length * rate - 0.001) + 1)
	if pieces.size() > 1 and frames % 2 == 0:   # one where a clip that goes back turns
		frames += 1
	var samples := PackedFloat32Array()
	samples.resize(frames * (moved.size() * 10 + (0 if goes.is_empty() else 7)))
	var o := 0
	for f in frames:
		var clock := length * f / (frames - 1)
		var tm := _time_in(_piece_at(pieces, clock), clock)
		for bi: int in moved:
			var pose: Array = moves[bi].call(tm)
			var p: Vector3 = pose[0]
			var r: Quaternion = pose[1]
			var s: Vector3 = pose[2]
			samples[o] = p.x
			samples[o + 1] = p.y
			samples[o + 2] = p.z
			samples[o + 3] = r.x
			samples[o + 4] = r.y
			samples[o + 5] = r.z
			samples[o + 6] = r.w
			samples[o + 7] = s.x
			samples[o + 8] = s.y
			samples[o + 9] = s.z
			o += 10
	# How far the object has gone at each frame, in its own space as the clip starts: what keeps the root where it was on it
	if not goes.is_empty():
		var above: Transform3D = root.above
		var under := above.affine_inverse()
		var before := Transform3D.IDENTITY   # how far the pieces before this one took it
		var piece: Array = pieces[0]
		var start := _root_at(anim, goes, root, piece[2]).affine_inverse()
		for f in frames:
			var clock := length * f / (frames - 1)
			while clock >= piece[1] and piece != pieces[-1]:
				before = before * _root_at(anim, goes, root, piece[3]) * start
				piece = pieces[pieces.find(piece) + 1]
				start = _root_at(anim, goes, root, piece[2]).affine_inverse()
			var gone := above * before * _root_at(anim, goes, root, _time_in(piece, clock)) * start * under
			var turned := gone.basis.get_rotation_quaternion().normalized()
			for v: float in [gone.origin.x, gone.origin.y, gone.origin.z, turned.x, turned.y, turned.z, turned.w]:
				samples[o] = v
				o += 1
	# packages/animator's file: "PURRCLIP", its version, the tracks, the frames and whether the root's motion follows
	var bytes := "PURRCLIP".to_ascii_buffer()
	bytes.append_array(PackedInt32Array([1, moved.size(), frames, 0 if goes.is_empty() else 1]).to_byte_array())
	bytes.append_array(samples.to_byte_array())
	return {"frames": frames, "tracks": moved.size(), "trackOf": track_of, "rooted": not goes.is_empty(), "bytes": bytes}


# Where the root motion's tracks have the root at a time, under its parent
static func _root_at(anim: Animation, goes: Dictionary, root: Dictionary, time: float) -> Transform3D:
	var rest: Transform3D = root.rest
	if goes.has(Animation.TYPE_ROTATION_3D):
		rest.basis = Basis(anim.rotation_track_interpolate(goes[Animation.TYPE_ROTATION_3D], time).normalized())
	if goes.has(Animation.TYPE_POSITION_3D):
		rest.origin = anim.position_track_interpolate(goes[Animation.TYPE_POSITION_3D], time) * float(root.far)
	return rest


# When the clip meets a key of its animation. Two pieces that share the time they meet at meet it once, and so do a loop's ends
static func _met(pieces: Array, key: float, loops: bool) -> Array:
	var out := []
	for piece: Array in pieces:
		if piece[2] == piece[3] or key < minf(piece[2], piece[3]) or key > maxf(piece[2], piece[3]):
			continue
		var time := remap(key, piece[2], piece[3], piece[0], piece[1])
		if (out.is_empty() or time - out[-1] > 0.000001) and not (loops and not out.is_empty() and out[0] < 0.000001 and time > pieces[-1][1] - 0.000001):
			out.append(time)
	return out


# The animation's method keys: each an event of the method's name, with its last float, int and text, each time the clip
# meets it
static func _extract_clip_events(anim: Animation, pieces: Array, loops: bool) -> Array:
	var events := []
	for t in anim.get_track_count():
		if anim.track_get_type(t) != Animation.TYPE_METHOD or not anim.track_is_enabled(t):
			continue
		for k in anim.track_get_key_count(t):
			var event := {"time": 0.0, "function": str(anim.method_track_get_name(t, k))}
			if event.function == "":
				continue
			for a in anim.method_track_get_params(t, k):
				match typeof(a):
					TYPE_FLOAT: event["float"] = a
					TYPE_INT: event["int"] = a
					TYPE_STRING, TYPE_STRING_NAME: event["string"] = str(a)
			for time: float in _met(pieces, float(anim.track_get_key_time(t, k)), loops):
				events.append(event.merged({"time": time}, true))
	return events


# An advance expression's conditions: parameters, `not` one, and ones compared with a number, true or false, all of them
# to hold. Any other part is a fault: a transition without it would go at another time
static func _read_advance_expression(d: Dictionary, expr: String, where: String, conditions: Array) -> void:
	var compared := RegEx.create_from_string("^([A-Za-z_][A-Za-z0-9_]*)\\s*(>=|<=|==|!=|>|<)\\s*(\\S+)$")
	var named := RegEx.create_from_string("^(!|not\\s)?\\s*([A-Za-z_][A-Za-z0-9_]*)$")
	const MODES := {">": "Greater", ">=": "GreaterOrEqual", "<": "Less", "<=": "LessOrEqual", "==": "Equals", "!=": "NotEqual"}
	for raw in RegEx.create_from_string("\\s+and\\s+").sub(expr, "&&", true).split("&&"):
		var clause := raw.strip_edges()
		if expr == "":
			continue
		var c := compared.search(clause)
		var n := named.search(clause)
		if n != null and n.get_string(2) not in ["true", "false", "not", "and", "or"]:
			conditions.append({"mode": "If" if n.get_string(1) == "" else "IfNot", "parameter": _parameter(d, n.get_string(2), "Flag")})
		elif c != null and c.get_string(3) in ["true", "false"] and c.get_string(2) in ["==", "!="]:
			conditions.append({"mode": "If" if (c.get_string(3) == "true") == (c.get_string(2) == "==") else "IfNot",
				"parameter": _parameter(d, c.get_string(1), "Flag")})
		elif c != null and c.get_string(3).is_valid_float():
			var whole := c.get_string(3).is_valid_int() and c.get_string(2) in ["==", "!="]
			conditions.append({"mode": MODES[c.get_string(2)], "parameter": _parameter(d, c.get_string(1), "Int" if whole else "Float"),
				"threshold": float(c.get_string(3))})
		else:
			d.faults.append([UNREAD_EXPRESSION, ("The match can't read `%s` in the Advance Expression of `%s`'s transition from %s. It reads parameters: `speed > 2`, " + \
				"`crouched`, `not crouched` or `combo == 3`, joined with `and`. Work the rest out in a tick, set a parameter to it, and name that here.") % [
				clause if clause != "" else expr, d.node, where]])


# What the AnimationTree's own parameters are in the scene, which they begin at: its conditions and blend positions
static func _at_first(d: Dictionary, tree: AnimationTree, sm: AnimationNodeStateMachine) -> void:
	var at := "parameters/"
	if sm != tree.tree_root:   # (the only node of a blend tree)
		for prop in tree.tree_root.get_property_list():
			if str(prop.name).ends_with("/node") and tree.tree_root.get(prop.name) == sm:
				at += str(prop.name).get_slice("/", 1) + "/"
	var given := {}
	for name: String in d.parameters:
		given[name] = tree.get("%sconditions/%s" % [at, name])
	for state in _collect_state_names(sm):
		var node := sm.get_node(state)
		if node is AnimationNodeBlendSpace1D or node is AnimationNodeBlendSpace2D:
			var place: Variant = tree.get("%s%s/blend_position" % [at, state])
			var names: Array = d.blend.get(state, [state])
			for i in mini(names.size(), 2 if place is Vector2 else 1):
				given[names[i]] = place[i] if place is Vector2 else place
	for name: String in given:
		if given[name] != null and float(given[name]) != 0 and d.parameters.has(name):
			d.parameters[name]["value"] = float(given[name])


# A parameter by its name, which is all Godot says of one: a "Flag" is a bool, or a trigger where a script sets it as one
static func _parameter(d: Dictionary, name: String, kind: String) -> String:
	if not d.parameters.has(name):
		d.parameters[name] = {"name": name, "kind": kind}
	elif d.parameters[name].kind == "Flag" and kind != "Flag":   # compared with a number too
		d.parameters[name].kind = kind
	return name


static func _collect_state_names(sm: AnimationNodeStateMachine) -> Array[String]:
	var names: Array[String] = []
	var seen := {}
	for prop in sm.get_property_list():
		var pn := str(prop.name)
		if pn.begins_with("states/") and pn.ends_with("/node"):
			var sname := pn.substr(7, pn.length() - 12)
			if sname != "" and sname != "Start" and sname != "End" and sname != "Any" and sname != "AnyState" and not seen.has(sname):
				seen[sname] = true
				names.append(sname)
	# Also ensure any state referenced in transitions is included even if property enumeration order differed
	for i in sm.get_transition_count():
		for candidate in [str(sm.get_transition_from(i)), str(sm.get_transition_to(i))]:
			if candidate != "" and candidate != "Start" and candidate != "End" and candidate != "Any" and candidate != "AnyState" and not seen.has(candidate):
				if sm.has_node(candidate):
					seen[candidate] = true
					names.append(candidate)
	names.sort()
	return names


static func _find_purr_animator(node: Node) -> Node:
	for child in node.get_children():
		if child is PurrAnimator:
			return child
		var sc := child.get_script() as Script
		if sc != null and (sc.resource_path.ends_with("/purr_animator.gd") or sc.resource_path.ends_with("/PurrAnimator.cs")):
			return child
	return null


# The AnimationTree a node's PurrAnimator plays, null for a node with none
static func _tree_of(node: Node) -> AnimationTree:
	var purr_anim := _find_purr_animator(node)
	return _find_animation_tree(node, purr_anim) if purr_anim != null else null


## The node of a scene whose PurrAnimator plays `player`, whose Call Method keys are the match's then; null for none
static func who_plays(root: Node, player: AnimationPlayer) -> Node:
	for node: Node in [root] + root.find_children("*", "", true, false):
		if played_by(node) == player:
			return node
	return null


## The AnimationPlayer that a node's PurrAnimator plays, null for none
static func played_by(node: Node) -> AnimationPlayer:
	return _find_animation_player(node, _tree_of(node)) if _find_purr_animator(node) != null else null


static func _find_animation_tree(node: Node, purr_anim: Node) -> AnimationTree:
	if purr_anim != null:
		var path_val = _read_prop(purr_anim, "animation_tree", "AnimationTree", NodePath())
		if path_val is NodePath and not (path_val as NodePath).is_empty():
			var target := purr_anim.get_node_or_null(path_val as NodePath)
			if target is AnimationTree:
				return target as AnimationTree
		for child in purr_anim.get_children():
			if child is AnimationTree:
				return child as AnimationTree
	for child in node.get_children():
		if child is AnimationTree:
			return child as AnimationTree
	return null


# The state machine the tree is, or the only node of the blend tree it is; null for any other tree
static func _find_state_machine(root: AnimationNode) -> AnimationNodeStateMachine:
	if root is AnimationNodeStateMachine:
		return root
	var only: AnimationNode = null
	if root is AnimationNodeBlendTree:
		for prop in root.get_property_list():
			var pn := str(prop.name)
			if pn.begins_with("nodes/") and pn.ends_with("/node") and pn != "nodes/output/node":
				if only != null:
					return null
				only = root.get(pn)
	return only as AnimationNodeStateMachine


static func _find_animation_player(node: Node, tree: AnimationTree) -> AnimationPlayer:
	if tree != null and not tree.anim_player.is_empty():
		var target := tree.get_node_or_null(tree.anim_player)
		if target is AnimationPlayer:
			return target as AnimationPlayer
	for child in node.get_children():
		if child is AnimationPlayer:
			return child as AnimationPlayer
	if tree != null:
		for child in tree.get_children():
			if child is AnimationPlayer:
				return child as AnimationPlayer
	return null


static func _lookup_animation(player: AnimationPlayer, anim_name: String) -> Animation:
	if player == null or anim_name == "":
		return null
	if player.has_animation(anim_name):
		return player.get_animation(anim_name)
	for lib_name in player.get_animation_library_list():
		var lib := player.get_animation_library(lib_name)
		if lib != null and lib.has_animation(anim_name):
			return lib.get_animation(anim_name)
	return null


static func _read_prop(obj: Object, gd_name: String, cs_name: String, fallback):
	for p in obj.get_property_list():
		var pn := str(p.name)
		if pn == gd_name:
			return obj.get(gd_name)
		if pn == cs_name:
			return obj.get(cs_name)
	return fallback


static func _sanitize_ident(raw: String) -> String:
	var re := RegEx.create_from_string("[^A-Za-z0-9_]")
	var s := re.sub(raw, "_", true)
	if s == "":
		return "Ctrl"
	if s[0] >= "0" and s[0] <= "9":
		return "_" + s
	return s


static func _hash31(text: String) -> int:
	var h: int = 2166136261
	for b in text.to_utf8_buffer():
		h = ((h ^ b) * 16777619) & 0x7FFFFFFF
	return h if h != 0 else 1


static func _fmt_float(v: float) -> String:
	if is_nan(v) or is_inf(v):
		return "0.0"
	var s := str(v)
	return s if (s.contains(".") or s.contains("e") or s.contains("E")) else (s + ".0")
