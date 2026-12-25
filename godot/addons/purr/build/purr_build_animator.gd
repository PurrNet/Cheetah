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
## `bytes`]), walks (a character's, as Animator.RootMotionWalks has it), faults ([codes, message]), at (the scene's file)}.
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

	var raw_id := node_key if node_key != "" else name_
	if tree.tree_root.resource_path != "":
		raw_id = tree.tree_root.resource_path.get_file().get_basename()
	d["id"] = _sanitize_ident(raw_id) + "_" + str(_hash31(raw_id + "|" + name_))
	d["purr_name"] = "K_" + d.id
	d["player"] = player
	d["blend"] = _blend_parameters(_read_prop(purr_anim, "blend_parameters", "BlendParameters", {}))
	d["parameters"] = {}   # name: its JSON
	d["motions"] = []
	d["clip_of"] = {}      # animation: its clip's row
	d["node"] = name_
	var skeleton := _find_skeleton(node)
	var bones := _extract_skeleton(skeleton)
	d["bones"] = bones
	d["bone_of"] = {}
	for i in bones.size():
		d.bone_of[bones[i].name] = i
	d["root"] = _root_motion(d, node, tree, skeleton)
	d["walks"] = _walks(node)
	if d.apply_root_motion and d.root.is_empty() and tree.root_motion_track.is_empty():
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
				or tr.advance_mode == AnimationNodeStateMachineTransition.ADVANCE_MODE_DISABLED:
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
		if tr.switch_mode == AnimationNodeStateMachineTransition.SWITCH_MODE_AT_END \
				or (tr.advance_mode == AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO and t.conditions.is_empty()):
			t["hasExitTime"] = true
			t["exitTime"] = 1.0
		t["duration"] = maxf(float(tr.xfade_time), 0.0)
		if is_any:
			t["canTransitionToSelf"] = false
			anys.append(t)
		else:
			states[state_index[from_name]].transitions.append(t)

	if d.apply_root_motion and not d.root.is_empty() and not d.clips.any(func(c: Dictionary) -> bool: return c.get("rooted", false)):
		d.faults.append([UNPLAYED, ("`%s` has Apply Root Motion on, and none of the animations its states play has its AnimationTree's Root Motion Track, `%s`, " + \
			"so nothing would move it. Choose a track they have, or turn Apply Root Motion off.") % [name_, d.root.path]])

	for p: Dictionary in d.parameters.values():
		if p.kind == "Flag" and triggers.has(p.name):
			p.kind = "Trigger"
	d.controller = {"name": d.purr_name, "called": "%s's AnimationTree" % name_, "at": d.at, "parameters": d.parameters.values(),
		"layers": [{"name": "Base", "anys": anys}], "machines": [{"defaultState": default_state}], "states": states,
		"motions": d.motions, "bones": bones}
	return d


## The `Animator.Animated { ... }` component of a node with what `describe` said of it, or of none
static func component_expr(desc: Dictionary) -> String:
	if desc.get("purr_name", "") == "":
		return "Animator.Animated"
	var parts := PackedStringArray()
	parts.append("controller = Animator.Controller.%s" % str(desc.purr_name))
	if bool(desc.get("apply_root_motion", false)):
		parts.append("applyRootMotion = true")
	var spd := float(desc.get("speed", 1.0))
	if absf(spd - 1.0) > 0.00001:
		parts.append("speed = %s" % _fmt_float(spd))
	var walks: String = desc.get("walks", "")
	return "Animator.Animated { %s }" % ", ".join(parts) + (", Animator.RootMotionWalks { %s }" % walks if walks != "" else "")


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
		var wrong := _write(folder.path_join(file), files[file])
		if wrong != "":
			return wrong
	var path := source.path_join(FILE)
	if controllers.is_empty():
		for left: String in [path, path + ".map"]:
			if FileAccess.file_exists(left):
				DirAccess.remove_absolute(ProjectSettings.globalize_path(left))
		return ""
	# Where each controller and each name is, in a map of its own as game.purr has: a line added above one isn't another game
	var places := []
	var place := RegEx.create_from_string("^(.*?)(?::(\\d+))?(?::(\\d+))?$")
	var placed := func(one: Dictionary) -> Dictionary:
		var numbered := one.duplicate()
		var at := place.search(str(one.at))   # a path, from the project's folder or whole, then its line and column where it has them
		var path_ := at.get_string(1) if at.get_string(1).is_absolute_path() else ProjectSettings.globalize_path("res://" + at.get_string(1))
		numbered.at = places.size() + 1
		places.append("%d\t%s\t%d\t%d" % [numbered.at, path_.replace("\\", "/"), int(at.get_string(2)), maxi(int(at.get_string(3)), 1)])
		return numbered
	controllers = controllers.map(placed)
	var baked := {"purrbake": 1, "host": host, "animators": {
		"controllers": controllers, "clips": clips, "players": players, "uses": uses.map(placed), "clipEvents": events}}
	var unwritten := _write(path + ".map", "\n".join(places).to_utf8_buffer())
	return unwritten if unwritten != "" else _write(path, JSON.stringify(baked, " ", false, true).to_utf8_buffer())


# A file whose bytes are these is left alone: purr knows an unchanged game by its files' times
static func _write(path: String, bytes: PackedByteArray) -> String:
	if FileAccess.file_exists(path) and FileAccess.get_file_as_bytes(path) == bytes:
		return ""
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		return "Purr: can't write %s: %s. Close what has it open, and build again." % [path, error_string(FileAccess.get_open_error())]
	f.store_buffer(bytes)
	var err := f.get_error()
	f.close()
	return "" if err == OK else "Purr: can't write all of %s: %s. Check the disk has room, and build again." % [path, error_string(err)]


# The scene file a node is of, from the project's folder: where a message about its animator is
static func _scene_of(node: Node) -> String:
	var at := node
	while at != null and at.scene_file_path == "":
		at = at.owner if at.owner != null else at.get_parent()
	return at.scene_file_path.trim_prefix("res://") if at != null else ""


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
	var anim_name := str((anim_node as AnimationNodeAnimation).animation)
	if anim_name == "":
		anim_name = sname
	if not d.clip_of.has(anim_name):
		var anim := _lookup_animation(d.player, anim_name)
		if anim == null:
			d.faults.append([UNPLAYED, ("The state `%s` of `%s`'s AnimationTree plays the animation `%s`, which its AnimationPlayer doesn't have. " + \
				"Choose one of its animations, or add it to the AnimationPlayer.") % [sname, d.node, anim_name] if d.player != null else \
				"The AnimationTree of `%s` has no AnimationPlayer to play `%s` with. Set its Anim Player." % [d.node, anim_name]])
			return -1
		d.clip_of[anim_name] = _bake_clip(d, anim, anim_name)
	d.motions.append({"clip": d.clip_of[anim_name]})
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
	if int(space.get("blend_mode")) != 0:
		d.faults.append([UNPLAYED, "The %s `%s` of `%s` jumps from one point to the next, which the match doesn't do. Set its Blend Mode to Interpolated." % [
			kind, sname, d.node]])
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
	if count == 0 or (flat and m.plane.triangles.is_empty()):
		d.faults.append([UNPLAYED, "The %s `%s` of `%s` has %s. Add %s in the AnimationTree." % [kind, sname, d.node,
			"no triangle to blend in" if flat else "no points", "at least three points that aren't on one line" if flat else "one"]])
		return -1
	d.motions.append(m)
	return d.motions.size() - 1


# The clip's row among the bake's, by its name
static func _bake_clip(d: Dictionary, anim: Animation, anim_name: String) -> String:
	var row := "C_%s_%s_%d" % [d.id, _sanitize_ident(anim_name), d.clips.size()]
	var length := maxf(float(anim.length), 0.001)
	var clip := {"name": row, "called": anim_name, "length": length, "loop": anim.loop_mode != Animation.LOOP_NONE, "events": _extract_clip_events(anim)}
	clip.merge(_sample_clip(anim, length, d.bones, d.bone_of, d.root))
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


# What the AnimationTree's Root Motion Track says: {path, above (where that bone's or node's parent is, in the object), rest
# (where it is under that, where a clip doesn't say)}. {} for none. As in Godot, that track moves no bone: it's what the object goes by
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
	return {"path": path, "above": above, "rest": rest.orthonormalized()}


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


## The bone a body goes with, by the BoneAttachment3D it's under: {animator (the path of the node whose PurrAnimator plays
## that bone), on (Animator.OnBone's fields but `animated`)}. {} for a body under none, or one of a skeleton the match
## doesn't play
static func on_bone(root: Node, body: Node) -> Dictionary:
	if not body is CollisionObject3D:
		return {}
	var held := (body as Node3D).transform
	var at := body.get_parent() if body != root else null
	while at != null and not at is BoneAttachment3D:
		if at is Node3D:
			held = (at as Node3D).transform * held
		at = at.get_parent() if at != root else null
	var attached := at as BoneAttachment3D
	if attached == null or attached.get_override_pose():   # (which moves its bone, not the other way)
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
	if object is CollisionObject3D:   # an object with a body has no size in the match
		model = Transform3D(Basis.from_scale(_size_of(root, object as Node3D)), Vector3.ZERO) * model
	var turn := model.basis.get_rotation_quaternion().normalized()
	var axis := held.basis.get_rotation_quaternion().normalized()
	var size := model.basis.get_scale()
	return {"animator": str(root.get_path_to(object)), "on": ("bone = %d, shape = Animator.BoneShape.Body, at = %s, turn = %s, scale = %s, center = %s, axis = %s" % [
		bone, _fmt_vector(model.origin), _fmt_turn(turn), _fmt_vector(size), _fmt_vector(held.origin), _fmt_turn(axis)])}


static func _size_of(root: Node, node: Node3D) -> Vector3:
	var size := Vector3.ONE
	var at: Node = node
	while at != null:
		if at is Node3D:
			size *= (at as Node3D).transform.basis.get_scale()
		at = at.get_parent() if at != root else null
	return size


static func _fmt_vector(v: Vector3) -> String:
	return "float3(%s, %s, %s)" % [_fmt_float(v.x), _fmt_float(v.y), _fmt_float(v.z)]


static func _fmt_turn(q: Quaternion) -> String:
	return "quaternion(%s, %s, %s, %s)" % [_fmt_float(q.x), _fmt_float(q.y), _fmt_float(q.z), _fmt_float(q.w)]


# {frames, tracks, trackOf, rooted, bytes}: the poses of the bones the animation moves and how far its root motion goes
# from its start, evenly spaced from its start to its end, 60 a second or more. {} where it moves nothing
static func _sample_clip(anim: Animation, length: float, bones: Array, bone_of: Dictionary, root: Dictionary) -> Dictionary:
	var tracks := {Animation.TYPE_POSITION_3D: {}, Animation.TYPE_ROTATION_3D: {}, Animation.TYPE_SCALE_3D: {}}   # type: {bone: track}
	var goes := {}   # the root motion's, type: track
	for t in anim.get_track_count():
		var path := anim.track_get_path(t)
		if not root.is_empty() and path == root.path and tracks.has(anim.track_get_type(t)):
			if anim.track_get_type(t) != Animation.TYPE_SCALE_3D:
				goes[anim.track_get_type(t)] = t
		elif tracks.has(anim.track_get_type(t)) and path.get_subname_count() > 0 and bone_of.has(str(path.get_subname(0))):
			tracks[anim.track_get_type(t)][bone_of[str(path.get_subname(0))]] = t
	var positions: Dictionary = tracks[Animation.TYPE_POSITION_3D]
	var rotations: Dictionary = tracks[Animation.TYPE_ROTATION_3D]
	var scales: Dictionary = tracks[Animation.TYPE_SCALE_3D]
	var track_of := []
	var moved := []
	for bi in bones.size():
		var moves := positions.has(bi) or rotations.has(bi) or scales.has(bi)
		track_of.append(moved.size() if moves else -1)
		if moves:
			moved.append(bi)
	if moved.is_empty() and goes.is_empty():
		return {}

	var rate := maxf(60.0, 1.0 / float(anim.step)) if float(anim.step) > 0.0001 else 60.0
	var frames := maxi(2, ceili(length * rate - 0.001) + 1)
	var samples := PackedFloat32Array()
	samples.resize(frames * (moved.size() * 10 + (0 if goes.is_empty() else 7)))
	var o := 0
	for f in frames:
		var tm := length * f / (frames - 1)
		for bi: int in moved:
			var rest: Dictionary = bones[bi]
			var p := anim.position_track_interpolate(positions[bi], tm) if positions.has(bi) else Vector3(rest.position[0], rest.position[1], rest.position[2])
			var r := anim.rotation_track_interpolate(rotations[bi], tm).normalized() if rotations.has(bi) else \
				Quaternion(rest.rotation[0], rest.rotation[1], rest.rotation[2], rest.rotation[3])
			var s := anim.scale_track_interpolate(scales[bi], tm) if scales.has(bi) else Vector3(rest.scale[0], rest.scale[1], rest.scale[2])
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
		var start := _root_at(anim, goes, root.rest, 0.0).affine_inverse()
		for f in frames:
			var gone := above * _root_at(anim, goes, root.rest, length * f / (frames - 1)) * start * under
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
static func _root_at(anim: Animation, goes: Dictionary, rest: Transform3D, time: float) -> Transform3D:
	if goes.has(Animation.TYPE_ROTATION_3D):
		rest.basis = Basis(anim.rotation_track_interpolate(goes[Animation.TYPE_ROTATION_3D], time).normalized())
	if goes.has(Animation.TYPE_POSITION_3D):
		rest.origin = anim.position_track_interpolate(goes[Animation.TYPE_POSITION_3D], time)
	return rest


# The animation's method keys: each an event of the method's name, with its last float, int and text
static func _extract_clip_events(anim: Animation) -> Array:
	var events := []
	for t in anim.get_track_count():
		if anim.track_get_type(t) != Animation.TYPE_METHOD:
			continue
		for k in anim.track_get_key_count(t):
			var event := {"time": float(anim.track_get_key_time(t, k)), "function": str(anim.method_track_get_name(t, k))}
			if event.function == "":
				continue
			for a in anim.method_track_get_params(t, k):
				match typeof(a):
					TYPE_FLOAT: event["float"] = a
					TYPE_INT: event["int"] = a
					TYPE_STRING, TYPE_STRING_NAME: event["string"] = str(a)
			events.append(event)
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
