## Nodes turned by their angles, which Godot keeps as a script set them: past 90 degrees about x, and past a whole round
extends "res://harness/cases_3d.gd"

const ANGLES := {"number": {"within": 0.005, "ticks": 0}, "turn": {"within": 0.5, "ticks": 0}, "count": {"ticks": 0}}
const WAYS := 24   # those of scripts/turner.gd
const LOOK_AT := 14
# Plain nodes that others stand on: where one is, how it's turned (degrees) and scaled
const PLAIN := {
	"turned": [Vector3(1, 0, 2), Vector3(0, 60, 0), Vector3.ONE],
	"tilted": [Vector3(1, 0, 2), Vector3(30, 60, 10), Vector3.ONE],
	"scaled": [Vector3(1, 0, 2), Vector3(0, 60, 0), Vector3(2, 2, 2)],
	"uneven": [Vector3(1, 0, 2), Vector3.ZERO, Vector3(3, 1, 2)],
	"mirrored": [Vector3(1, 0, 2), Vector3(0, 60, 0), Vector3(-1, 1, 1)],
}


func _node(name: String, file: String, values := {}, turned := Vector3.ZERO, under: Node = null) -> Node:
	var node := add(Node3D.new(), name, under) as Node3D
	node.rotation_degrees = turned
	return script(node, file, values)


func _plain(which: String) -> Node3D:
	var node := add(Node3D.new(), "Plain") as Node3D
	node.position = PLAIN[which][0]
	node.rotation_degrees = PLAIN[which][1]
	node.scale = PLAIN[which][2]
	return node


# 60 random ways to turn a node, for scripts/turner.gd. `looks`: `look_at` among them
func _ways(seed_of_it: int, looks := true) -> Dictionary:
	var random := RandomNumberGenerator.new()
	random.seed = seed_of_it
	var ways: Array[int] = []
	var by: Array[Vector3] = []
	for tick in 60:
		var way := random.randi() % WAYS
		ways.append(way if looks or way != LOOK_AT else 0)
		by.append(Vector3(random.randf_range(-3, 3), random.randf_range(-7, 7), random.randf_range(-4, 4)))
	return {"ways": ways, "by": by}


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
		watch(_node("Turner", "turner", _ways(i + 20), Vector3(20, 40, 10)), "turn angles")   # (none of these comes to exactly half a turn, whose sign is either)

	# The same on a plain node: the angles are those on it, as a script set them
	for plain: String in PLAIN:
		scenario("wheel_rolls_under_%s" % plain, 3.0, "A wheel under a %s parent rolls by `rotation.x += turn`." % plain, ANGLES)
		watch(_node("Wheel", "wheel", {}, Vector3(0, 40, 0), _plain(plain)), "turn angles")
		scenario("door_counts_rounds_under_%s" % plain, 3.5, "A door under a %s parent turns by `rotation_degrees.y += turn`, and counts a round at 360 degrees." % plain, ANGLES)
		watch(_node("Door", "door", {}, Vector3.ZERO, _plain(plain)), "turn rounds angle")
		for how: String in ["itself", "through_a_function"]:
			scenario("turns_one_under_%s_%s" % [plain, how], 3.0, "A node turns another, under a %s parent, by its angles, %s." % [plain, how.replace("_", " ")], ANGLES)
			var turns := _node("Turns", "turns_others", {"by": Vector3(4, 3, 0), "through": how != "itself"}, Vector3(0, 20, 0))
			var on := _node("On", "turned", {}, Vector3(0, 40, 0), _plain(plain))
			turns.set("on", on)
			watch(turns, "angles")
			watch(on, "turn")
		if plain != "uneven":   # (cases/parents.gd has `look_at` and `global_rotation` under one)
			for i in 3:
				scenario("turned_every_way_under_%s_%d" % [plain, i + 1], 1.0, "A node under a %s parent sets its angles and turns and moves itself, 60 random ways, and reads its angles after each." % plain, ANGLES)
				watch(_node("Turner", "turner", _ways(i + 20, plain != "mirrored"), Vector3(20, 40, 10), _plain(plain)), "turn angles")   # (a flipped parent's `look_at` comes to exactly half a turn about z)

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
