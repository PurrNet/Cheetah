## Nodes turned by their angles, which Godot keeps as a script set them: past 90 degrees about x, and past a whole round
extends "res://harness/cases_3d.gd"

const ANGLES := {"number": {"within": 0.005, "ticks": 0}, "turn": {"within": 0.5, "ticks": 0}, "count": {"ticks": 0}}
const WAYS := 24   # those of scripts/turner.gd


func _node(name: String, file: String, values := {}, turned := Vector3.ZERO, under: Node = null) -> Node:
	var node := add(Node3D.new(), name, under) as Node3D
	node.rotation_degrees = turned
	return script(node, file, values)


func cases() -> void:
	scenario("wheel_rolls", 3.0, "A wheel turned 40 degrees to the side rolls by `rotation.x += turn`.", ANGLES)
	watch(_node("Wheel", "wheel", {}, Vector3(0, 40, 0)), "turn angles")
	scenario("door_counts_rounds", 3.5, "A door turns by `rotation_degrees.y += turn`, and counts a round at 360 degrees.", ANGLES)
	watch(_node("Door", "door"), "turn rounds angle")

	for how: String in ["itself", "through_a_function"]:
		for whose: String in ["child", "other"]:
			scenario("turns_a_%s_%s" % [whose, how], 3.0, "A node turns a %s node of its by its angles, %s." % [whose, how.replace("_", " ")], ANGLES)
			var turns := _node("Turns", "turns_others", {"by": Vector3(4, 3, 0), "through": how != "itself"}, Vector3(0, 20, 0))
			var on := _node("On", "turned", {}, Vector3(0, 40, 0), turns if whose == "child" else null)
			turns.set("on", on)
			watch(turns, "angles")
			watch(on, "turn")

	scenario("turns_those_in_a_list", 3.0, "A node turns a child and another node by their angles, each from a list it was put in.", ANGLES)
	var lists := _node("Lists", "turns_a_list", {"by": Vector3(4, 3, 0)}, Vector3(0, 20, 0))
	var first := _node("One", "turned", {}, Vector3(0, 40, 0), lists)
	var second := _node("Other", "turned", {}, Vector3(0, 40, 0))
	lists.set("one", first)
	lists.set("other", second)
	watch(lists, "angles other_angles")
	watch(first, "turn")
	watch(second, "turn")

	scenario("made_with_angles", 1.0, "A node makes another with angles past a round, and turns it on.", ANGLES)
	after(0.1)   # (when a node made in a tick first runs is another matter)
	watch(_node("Maker", "maker", {}, Vector3(0, 30, 0)), "angles heading")

	# Every way there is to set a node's angles, or to have Godot work them out anew, one a tick
	for i in 12:
		scenario("turned_every_way_%d" % (i + 1), 1.0, "A node sets its angles and turns and moves itself, 60 random ways, and reads its angles after each.", ANGLES)
		var random := RandomNumberGenerator.new()
		random.seed = i + 20   # (none of these comes to exactly half a turn, whose sign is either)
		var ways: Array[int] = []
		var by: Array[Vector3] = []
		for tick in 60:
			ways.append(random.randi() % WAYS)
			by.append(Vector3(random.randf_range(-3, 3), random.randf_range(-7, 7), random.randf_range(-4, 4)))
		watch(_node("Turner", "turner", {"ways": ways, "by": by}, Vector3(20, 40, 10)), "turn angles")

	for slides in [false, true]:
		scenario("character_turned%s" % ("_that_slides" if slides else ""), 0.4, "A CharacterBody3D turns by its angles%s." % (", and calls move_and_slide()" if slides else ""), ANGLES)
		watch(script(body(CharacterBody3D.new(), "Body", ball(0.5), Vector3.ZERO), "character_turner", {"slides": slides}), "angles")
	scenario("area_turned", 0.4, "An Area3D turns by its angles.", ANGLES)
	watch(script(body(Area3D.new(), "Body", ball(0.5), Vector3.ZERO), "area_turner"), "angles")
	for synced in [false, true]:
		scenario("platform_turned%s" % ("_synced" if synced else ""), 0.4, "An AnimatableBody3D turns by its angles%s." % (", with Sync To Physics" if synced else ""),
			ANGLES.merged({"number": {"within": 0.005, "ticks": 1}}, true))   # (Godot puts a synced one there a tick later)
		after(0.1)
		var platform := body(AnimatableBody3D.new(), "Body", ball(0.5), Vector3.ZERO) as AnimatableBody3D
		platform.sync_to_physics = synced
		watch(script(platform, "animatable_turner"), "angles")
	for frozen: String in ["", "_frozen", "_frozen_kinematic"]:
		scenario("body_turned" + frozen, 0.4, "A RigidBody3D with no gravity%s turns by its angles." % {"_frozen": ", frozen,", "_frozen_kinematic": ", frozen as Kinematic,"}.get(frozen, ""), ANGLES)
		var rigid := body(RigidBody3D.new(), "Body", ball(0.5), Vector3.ZERO) as RigidBody3D
		rigid.gravity_scale = 0.0
		rigid.can_sleep = false
		rigid.freeze = frozen != ""
		rigid.freeze_mode = RigidBody3D.FREEZE_MODE_KINEMATIC if frozen.ends_with("kinematic") else RigidBody3D.FREEZE_MODE_STATIC
		watch(script(rigid, "rigid_turner"), "angles")
