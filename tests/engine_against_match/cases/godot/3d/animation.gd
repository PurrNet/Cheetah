## Animation of a Skeleton3D's bones, and of what is on them
extends "res://harness/cases_3d.gd"


func cases() -> void:
	load("res://harness/animated.gd").new().cases(self)
	load("res://harness/animated_sets.gd").new().cases(self)

	for synced in [false, true]:
		scenario("hitbox_on_a_bone%s" % ("_synced" if synced else ""), 2.0, "A ray at an AnimatableBody3D on a BoneAttachment3D, whose bone goes along, with Sync To Physics %s." % ("on, as it is by itself" if synced else "off"), {"number": {"ticks": 3}, "flag": {"ticks": 3}, "place": LOOPS.merged({"ticks": 2})})
		after(0.1)
		var bones := dancer({"Move": slide(1.0, Animation.LOOP_LINEAR, 0, 2)}, machine({"Move": "Move"}, [["Start", "Move"]])).get_node("Rig")
		var holds := add(BoneAttachment3D.new(), "Holds", bones) as BoneAttachment3D
		holds.bone_name = "Root"
		(body(AnimatableBody3D.new(), "Box", box(Vector3.ONE), Vector3.ZERO, Vector3.ZERO, holds) as AnimatableBody3D).sync_to_physics = synced
		var eye := add(Node3D.new(), "Eye") as Node3D
		eye.position = Vector3(1, 3, 0)
		watch(script(eye, "seer", {"how": "all"}), "hit at")
	scenario("root_motion", 2.0, "A node moved by its AnimationTree's Root Motion, which loops.", {"place": {"within": 0.05, "ticks": 2}})
	var node := dancer({"Move": slide(1.0, Animation.LOOP_LINEAR, 0, 2)}, machine({"Move": "Move"}, [["Start", "Move"]]), "dancer", {}, {"apply_root_motion": true})
	node.rotation_degrees = Vector3(0, 90, 0)
	(node.get_node("AnimationTree") as AnimationTree).root_motion_track = ^"Rig:Root"
	watch(node, "place")
