extends SceneTree

var sampled := 0
var last_tick := -1
var web: WebFrame
var bound: Array   # The names the actor's skeleton is bound by


# Replay the live packet through the HTML5 view adapter without a JavaScriptBridge: the extension has the program's part.
class WebFrame extends PurrWebSimulation:
	var raw: PackedByteArray
	var here: Object

	func view() -> PackedByteArray:
		return raw

	func _shown_follow(reads: PackedByteArray) -> int:
		return 1 if here._page_follow(here.schema(), reads) else 0

	func _shown_let_go(slot: int) -> void:
		here._page_let_go(slot)

	func _shown_step() -> PackedByteArray:
		return here._page_step(raw)

	func status() -> Dictionary:
		return {}


func check_web(runner: PurrRunner, t: float) -> bool:
	if web == null:
		web = WebFrame.new()
		web._running = true
		web.here = runner.simulation
		web._schema = runner.schema
	web.raw = runner.simulation.view()
	var step := web.view_step()
	if step.size() != 29 or step[24] or step[21] == null or step[21].size() != 12:   # four rigs, three each: a slot, its bones' names and its pose
		return false
	var at: int = range(0, 12, 3).filter(func(i: int) -> bool: return step[21][i + 1][0] == "Root")[0]
	var names: Array = step[21][at + 1]
	var pose: PackedFloat32Array = step[21][at + 2]
	# One controller's names are one Array, decoded once, here and in the extension
	var now: Array = runner._slot_bone_names.values().filter(func(of: Array) -> bool: return of[0] == "Root")[0]
	if bound.is_empty():
		bound = [names, now]
	if not is_same(bound[0], names) or not is_same(bound[1], now):
		printerr("FAIL: a controller's bones were decoded again")
		return false
	return names == ["Root", "Tip"] and pose.size() == 20 and absf(pose[0] - (2 + 4 * t)) < 0.0001 \
		and absf(pose[15] - sin(PI * t / 4)) < 0.0001 and absf(pose[19] - (1 + t)) < 0.0001


func _initialize() -> void:
	var clips := PurrBuild.SOURCE.path_join("clips")
	var files := Array(DirAccess.get_files_at(clips))
	var raise := files.filter(func(f: String) -> bool: return "Raise" in f)
	var walk := files.filter(func(f: String) -> bool: return "Walk" in f)
	if files.size() != 2 or raise.size() != 1 or walk.size() != 1 or not check_samples(FileAccess.get_file_as_bytes(clips.path_join(raise[0]))):
		printerr("FAIL: expected a two-track PURRCLIP matching the 62 reference poses, and a walk's: %s" % str(files))
		quit(1)
		return
	# The walk's root track is its root motion, 7 floats a frame after the one bone's poses
	if FileAccess.get_file_as_bytes(clips.path_join(walk[0])).size() != 24 + 62 * (40 + 28):
		printerr("FAIL: the walk's clip has no root motion")
		quit(1)
		return
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# A node's body in the match
func body_of(runner: PurrRunner, node: Node) -> Dictionary:
	for row: Dictionary in runner.packet.entities:
		if runner._node_of(row) == node:
			return row.components.get("Box3D.Body", {})
	return {}


func check_samples(bytes: PackedByteArray) -> bool:
	# 1.01 seconds: not whole frames of a sixtieth, so the clip plays them a little faster to end at its last
	if bytes.size() != 24 + 62 * 80 or bytes.slice(0, 8).get_string_from_ascii() != "PURRCLIP" \
			or bytes.decode_u32(12) != 2 or bytes.decode_u32(16) != 62:
		return false
	for frame in 62:
		var t := frame / 61.0
		var expected := [2 + 4 * t, 0, 0, 0, 0, 0, 1, 1, 1, 1,
			0, 3, 0, 0, 0, sin(PI * t / 4), cos(PI * t / 4), 1, 1, 1 + t]
		for i in expected.size():
			var value := bytes.decode_float(24 + frame * 80 + i * 4)
			if not is_finite(value) or absf(value - expected[i]) > 0.000001:
				printerr("frame %d component %d expected %f, got %f" % [frame, i, expected[i], value])
				return false
	return true


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if not current_scene or not runner or not runner.packet:
		return false
	var tick := runner.packet.tick
	if tick <= last_tick:
		return false
	last_tick = tick
	var walker := current_scene.get_node("Walker") as Node3D
	var legs := walker.get_node("Rig") as Skeleton3D
	var rig := current_scene.get_node("Actor/Rig") as Skeleton3D
	var t := (rig.get_bone_pose_position(0).x - 2.0) / 4.0
	if t > 0.0: # Poses are shown
		if not legs.get_bone_pose_position(0).is_equal_approx(Vector3(0, 1, 0)):
			printerr("FAIL: the root motion moved its bone too, to %s" % legs.get_bone_pose_position(0))
			quit(1)
			return false
		if not check_web(runner, t):
			printerr("FAIL: Godot Web pose at %f disagreed with the reference" % t)
			quit(1)
			return false
		var rot := rig.get_bone_pose_rotation(1)
		var scale := rig.get_bone_pose_scale(1)
		if absf(rot.z - sin(PI * t / 4)) > 0.0001 or absf(rot.w - cos(PI * t / 4)) > 0.0001 \
				or absf(scale.z - (1.0 + t)) > 0.0001 or absf(rig.get_bone_pose_position(1).y - 3.0) > 0.0001:
			printerr("FAIL: pose at %f had rotation %s and scale %s" % [t, rot, scale])
			quit(1)
		elif is_equal_approx(t, 1.0) and sampled >= 3:
			# It faces along x: 4 m of its own forward, on the floor
			if absf(walker.position.x - 14.0) < 0.01 and absf(walker.position.z) < 0.001 and absf(walker.position.y) < 0.03:
				# What it holds went with it, by the bone's place at the end: the match's own bodies, not their nodes alone
				var tip := walker.global_transform * legs.get_bone_global_pose(1)
				for held: Array in [["Blade", Vector3(1, 0, 0)], ["Guard", Vector3(0, 0, 0.5)]]:
					var node := legs.get_node("Hand/" + held[0]) as Node3D
					var its := body_of(runner, node)
					if not node.global_position.is_equal_approx(tip * held[1]) or its.is_empty() or not its.position.is_equal_approx(tip * held[1]) \
							or absf(its.rotation.dot(tip.basis.get_rotation_quaternion())) < 0.9999:
						printerr("FAIL: %s is at %s, its body %s, and its bone has it at %s" % [held[0], node.global_position, its, tip * held[1]])
						quit(1)
						return false
				# ...and so did plain nodes on bones, as the match's own code read them: where each tick's pose had them
				var actor := current_scene.get_node("Actor")
				var astray := float(actor.get("astray") if "astray" in actor else actor.get("Astray"))
				var reached: Vector3 = actor.get("reached") if "reached" in actor else actor.get("Reached")
				var muzzle := legs.get_node("Hand/Muzzle") as Node3D
				var out := tip * Vector3(1, 0, 0.5)   # half a meter in front, and slid a meter by its own code
				var aimed: Vector3 = walker.get("aimed") if "aimed" in walker else walker.get("Aimed")
				var seen: Vector3 = muzzle.get("seen") if "seen" in muzzle else muzzle.get("Seen")
				if astray > 0.001 or absf(reached.x - 6.0) > 0.001:
					printerr("FAIL: the match read its Grip at %s, and up to %f from the tick's pose" % [reached, astray])
					quit(1)
					return false
				for at: Vector3 in [aimed, seen, muzzle.global_position]:
					if at.distance_to(out) > 0.01:
						printerr("FAIL: the Muzzle is read at %s by the walker and %s by itself, and shown at %s: its bone, and the meter it slid, have it at %s" % [aimed, seen, muzzle.global_position, out])
						quit(1)
						return false
				# ...and a bone code turns takes the body on it along
				var pole := walker.global_transform * Transform3D(Basis(Vector3(0, 0, 1), 0.5), Vector3(0, 2, 0))
				var pennant := legs.get_node("Mast/Pennant") as Node3D
				var flown := body_of(runner, pennant)
				if not legs.get_bone_pose_rotation(2).is_equal_approx(Quaternion(Vector3(0, 0, 1), 0.5)) or flown.is_empty() \
						or flown.position.distance_to(pole * Vector3(1, 0, 0)) > 0.01 or pennant.global_position.distance_to(pole * Vector3(1, 0, 0)) > 0.01:
					printerr("FAIL: the bone code turned is shown at %s, with a body at %s, shown at %s, which it has at %s" % [legs.get_bone_pose_rotation(2), flown.get("position"), pennant.global_position, pole * Vector3(1, 0, 0)])
					quit(1)
					return false
				# ...and markers with no script, which fields are set to
				var on_point := tip * Vector3(0, 0.25, 0.5)
				for its: Array in [["pointed", "Hand/Point", tip * Vector3(0, 0, 0.5)], ["deepest", "Hand/Point/Deep", on_point], ["handed", "../../Actor/Rig/Holds", rig.global_transform * rig.get_bone_global_pose(0).origin]]:
					var read: Vector3 = walker.get(its[0]) if its[0] in walker else walker.get(str(its[0]).to_pascal_case())
					var there := (legs.get_node(its[1]) as Node3D).global_position
					if read.distance_to(its[2]) > 0.01 or there.distance_to(its[2]) > 0.01:
						printerr("FAIL: %s, with no script, is read at %s and shown at %s: its bone has it at %s" % [its[1], read, there, its[2]])
						quit(1)
						return false
				print("passed: %d intermediate poses and final pose, and a character its animation walked 4 m with a body on its bone" % sampled)
				web.free()
				quit(0)
		else:
			sampled += 1
	if tick > 120:
		printerr("FAIL: missing poses, samples=%d root=%s, or the walker at %s instead of (14, 0, 0)" % [sampled, rig.get_bone_pose_position(0), walker.position])
		quit(1)
	return false
