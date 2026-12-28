## Bones that reach for places the match gives them (PurrAnimator.set_ik_position and the others), through a model that's
## turned, moved and sized under its node: shown there and read there by the match in the same tick, and let go of after.
##   godot --headless --path <project> --script res://tests/animator/ik.gd
extends SceneTree

const REST := Vector3(-9.8, 2.9, -0.8)   # the hand with no goal

var reached := 0
var last_tick := -1


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# A field by its GDScript name, or C#'s
func of(node: Node, field: String) -> Variant:
	return node.get(field) if field in node else node.get(field.to_pascal_case())


func near(at: Vector3, there: Vector3, what: String) -> bool:
	if at.distance_to(there) < 0.002:
		return true
	printerr("FAIL: %s is at %s, not at %s" % [what, at, there])
	quit(1)
	return false


func shown(rig: Skeleton3D, bone: String) -> Transform3D:
	return rig.global_transform * rig.get_bone_global_pose(rig.find_bone(bone))


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if not current_scene or not runner or not runner.packet or runner.packet.tick <= last_tick:
		return false
	last_tick = runner.packet.tick
	var reacher := current_scene.get_node("Reacher") as Node3D
	var rig := reacher.get_node("Model/Rig") as Skeleton3D
	var ticks: int = of(reacher, "ticks")
	if ticks > 5 and ticks <= 60:
		var hand := shown(rig, "RightHand")
		var goal: Vector3 = of(reacher, "goal")
		if not near(hand.origin, goal, "the hand") or not near(of(reacher, "felt"), goal, "the hand, as the match reads it,"):
			return false
		var grip: Quaternion = of(reacher, "grip")
		if absf(hand.basis.get_rotation_quaternion().dot(grip)) < 0.9999:
			printerr("FAIL: the hand is turned %s, not %s" % [hand.basis.get_rotation_quaternion(), grip])
			quit(1)
			return false
		var shoulder := shown(rig, "RightUpperArm").origin
		var bent := shown(rig, "RightLowerArm").origin - shoulder
		var along := (goal - shoulder).normalized()
		var hint: Vector3 = of(reacher, "elbow") - shoulder
		if (bent - along * along.dot(bent)).normalized().dot((hint - along * along.dot(hint)).normalized()) < 0.999:
			printerr("FAIL: the elbow is at %s of the shoulder, away from its hint %s" % [bent, hint])
			quit(1)
			return false
		var head := shown(rig, "Head")
		if head.basis.z.normalized().dot((of(reacher, "sight") - head.origin).normalized()) < 0.9999:
			printerr("FAIL: the head at %s faces %s, not %s" % [head.origin, head.basis.z, of(reacher, "sight")])
			quit(1)
			return false
		reached += 1
	var planter := current_scene.get_node("Planter") as Node3D
	var walked: int = of(planter, "walked")
	if walked > 5 and not near(of(planter, "felt"), of(planter, "planted"), "the foot, as the match reads it,"):
		return false
	if ticks > 65 and walked > 80:
		var legs := planter.get_node("Rig") as Skeleton3D
		if absf(planter.global_position.x + 9.7) > 0.02:
			printerr("FAIL: the walker is at %s, not a third of a meter on" % planter.global_position)
			quit(1)
			return false
		if not near(shown(legs, "foot.L").origin, of(planter, "planted"), "the foot"):
			return false
		var skull := shown(legs, "skull")
		var way := (planter.global_position + Vector3(5.0, 1.7, 0.0) - skull.origin).normalized()
		if skull.basis.z.normalized().dot(way) < 0.9999:
			printerr("FAIL: the skull faces %s, not %s" % [skull.basis.z, way])
			quit(1)
			return false
		if not near(shown(rig, "RightHand").origin, REST, "the hand let go of") or not near(of(reacher, "after"), REST, "the hand let go of, as the match reads it,"):
			return false
		if reached < 10:
			printerr("FAIL: %d frames alone showed the hand's goal" % reached)
			quit(1)
			return false
		print("passed: a hand, a foot and two heads where the match has them, over %d frames" % reached)
		quit(0)
	elif runner.packet.tick > 400:
		printerr("FAIL: no end after %d ticks: %d, %d" % [runner.packet.tick, ticks, walked])
		quit(1)
	return false
