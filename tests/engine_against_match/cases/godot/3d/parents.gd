## Nodes under nodes that are moved, turned, scaled and mirrored, and what stands on them
extends "res://harness/cases_3d.gd"

# A parent as scenes have them: where it is, how it's turned (degrees) and scaled
const PARENTS := {
	"plain": [Vector3.ZERO, Vector3.ZERO, Vector3.ONE],
	"turned": [Vector3(1, 0, 2), Vector3(0, 60, 0), Vector3.ONE],
	"tilted": [Vector3(1, 0, 2), Vector3(30, 60, 10), Vector3.ONE],
	"scaled": [Vector3(1, 0, 2), Vector3(0, 60, 0), Vector3(2, 2, 2)],
	"uneven": [Vector3(1, 0, 2), Vector3.ZERO, Vector3(3, 1, 2)],
	"mirrored": [Vector3(1, 0, 2), Vector3(0, 60, 0), Vector3(-1, 1, 1)],
}
const WAYS := {
	"position": Vector3(1, 0.5, 0), "global_position": Vector3(1, 0.5, 0), "translate": Vector3(1, 0.5, 0), "translate_object_local": Vector3(1, 0.5, 0),
	"global_translate": Vector3(1, 0.5, 0), "rotate": Vector3(0, 2, 0), "rotate_x": Vector3(2, 0, 0), "rotate_object_local": Vector3(2, 0, 0),
	"global_rotation": Vector3(0, 2, 0), "look_at": Vector3.ZERO, "forward": Vector3(0, 0, 2), "global_forward": Vector3(0, 0, 2)}


func _node(name: String, how: Array, under: Node = null) -> Node3D:
	var node := add(Node3D.new(), name, under) as Node3D
	node.position = how[0]
	node.rotation_degrees = how[1]
	node.scale = how[2]
	return node


# 60 random ways to move or turn a node by what a call gives that moves or turns it first, for scripts/shover.gd. Not in the world
# under an uneven parent, which cases above have
func _shoves(seed_of_it: int, uneven: bool) -> Dictionary:
	var random := RandomNumberGenerator.new()
	random.seed = seed_of_it
	var ways: Array[int] = []
	var by: Array[Vector3] = []
	for tick in 60:
		var way := random.randi() % 23
		ways.append(way if not uneven or not way in [5, 6, 7, 10, 18] else 3)
		by.append(Vector3(random.randf_range(-3, 3), random.randf_range(-3, 3), random.randf_range(-3, 3)))
	return {"ways": ways, "by": by}


func cases() -> void:
	for parent: String in PARENTS:
		for how: String in WAYS if parent != "uneven" else ["position", "global_position", "rotate", "look_at"]:
			scenario("%s_under_%s" % [how, parent], 0.5, "A node under a %s parent moves itself by `%s`." % [parent, how], {"turn": {"within": 0.5}, "place": {"within": 0.01}, "number": {"within": 0.01}})
			var goal := _node("Goal", [Vector3(4, 1, -3), Vector3.ZERO, Vector3.ONE])
			var child := _node("Child", [Vector3(0, 1, 1), Vector3(0, 20, 0), Vector3.ONE], _node("Parent", PARENTS[parent]))
			watch(script(child, "roamer", {"how": how, "amount": WAYS[how], "goal": goal if how == "look_at" else null}), "place turn size ahead there")

	for parent: String in ["plain", "turned", "scaled", "mirrored"]:
		scenario("turret_under_%s" % parent, 1.0, "A node turns, and its child and grandchild go with it, under a %s parent." % parent, {"turn": {"within": 0.5}, "place": {"within": 0.01}})
		var base := script(_node("Base", [Vector3(0, 1, 0), Vector3.ZERO, Vector3.ONE], _node("Parent", PARENTS[parent])), "pivot", {"turn": Vector3(0, 1.5, 0)})
		var gun := script(_node("Gun", [Vector3(0.5, 0.5, 0), Vector3.ZERO, Vector3.ONE], base), "pivot", {"turn": Vector3(1, 0, 0)})
		var tip := _node("Tip", [Vector3(0, 0, -2), Vector3(0, 90, 0), Vector3.ONE], gun)
		watch(gun, "place turn")
		watch(script(tip, "pivot"), "place turn size")
	scenario("grows", 1.0, "A node grows, and its child with it.")
	var growing := script(_node("Growing", [Vector3.ZERO, Vector3(0, 45, 0), Vector3.ONE]), "pivot", {"grow": Vector3(1, 0.5, 0)})
	watch(growing, "size")
	watch(script(_node("Child", [Vector3(1, 0, 0), Vector3.ZERO, Vector3.ONE], growing), "pivot"), "place size")

	for parent: String in PARENTS:
		scenario("shuttle_under_%s" % parent, 1.0, "A node goes to and fro under a %s parent, and turns back once it's there." % parent, {"turn": {"within": 0.5}, "place": {"within": 0.01}, "number": {"within": 0.01}})
		watch(script(_node("Child", [Vector3(0, 1, 1), Vector3(0, 20, 0), Vector3.ONE], _node("Parent", PARENTS[parent])), "shuttle"), "place turn size at turns sized")
	# What a call gives is worked out before the place is read, or after, as in Godot: on a plain node too. (Both lean about z, or
	# past 90 degrees about x they come to exactly half a turn about z, whose sign is either)
	for parent: String in PARENTS:
		for i in 4:
			scenario("shoved_first_under_%s_%d" % [parent, i + 1], 1.1, "A node under a %s parent moves and turns itself and a friend by what calls give that move or turn them first, 60 random ways." % parent, {"turn": {"within": 0.5, "ticks": 0}, "place": {"within": 0.01, "ticks": 0}, "number": {"within": 0.01, "ticks": 0}})
			var under := _node("Parent", PARENTS[parent])
			var friend := script(_node("Friend", [Vector3(2, 0, 1), Vector3(0, 50, 10), Vector3.ONE], under), "shover")
			watch(script(_node("Child", [Vector3(0, 1, 1), Vector3(0, 20, 10), Vector3.ONE], under), "shover", _shoves(i + 1, parent == "uneven").merged({"friend": friend})), "place turn own angles its_own its_angles")
			watch(friend, "place turn")

	# From a plain node, which the match doesn't have, to one it has and on to the next; and what's made beside one that's on it
	for parent: String in PARENTS:
		for keep: bool in [true, false]:
			scenario("hops_%s_from_%s" % ["keeping" if keep else "along", parent], 0.6, "A node under a %s parent goes to another by `reparent(node, %s)`, and to a third." % [parent, keep], {"turn": {"within": 0.5}, "place": {"within": 0.01}, "number": {"within": 0.01}})
			var first := script(_node("First", [Vector3(-2, 0, 0), Vector3(0, 45, 0), Vector3.ONE]), "pivot", {"way": Vector3(1, 0, 0)})
			var then := script(_node("Then", [Vector3(0, 0, -4), Vector3.ZERO, Vector3(2, 2, 2)]), "pivot")
			watch(script(_node("Child", [Vector3(0, 1, 1), Vector3(0, 20, 0), Vector3.ONE], _node("Parent", PARENTS[parent])), "hopper", {"first": first, "then": then, "keep": keep}), "place turn size at")
		for beside: bool in [true, false]:
			scenario("makes_%s_under_%s" % ["beside" if beside else "in_its_parent", parent], 0.5, "A node under a %s parent makes a scene by `%s`." % [parent, "add_sibling" if beside else "get_parent().add_child"], {"turn": {"within": 0.5}, "place": {"within": 0.01}, "number": {"within": 0.01}})
			watch(script(_node("Child", [Vector3(0, 1, 1), Vector3(0, 20, 0), Vector3.ONE], _node("Parent", PARENTS[parent])), "hatcher", {"beside": beside}), "place at on its_at its_on")

	# A wall under a node that goes, turns, grows or is mirrored: where it is, by a ray and by a ball that lands on it
	for how: Array in [["goes", {"way": Vector3(1, 0, 0)}, Vector3.ONE], ["turns", {"turn": Vector3(0, 0, 0.3)}, Vector3.ONE], ["scaled", {"way": Vector3(1, 0, 0)}, Vector3(2, 1, 2)],
			["mirrored", {"way": Vector3(1, 0, 0)}, Vector3(-1, 1, 1)], ["grows", {"grow": Vector3(0.5, 0, 0)}, Vector3.ONE]]:
		scenario("deck_that_%s" % how[0], 1.5, "A StaticBody3D 1.5 m beside the middle of a node (%s), with a ray and a character over it." % how[0], {"place": {"within": 0.25}, "flag": {"ticks": 3}})
		after(0.4)
		var pivot := script(_node("Pivot", [Vector3.ZERO, Vector3.ZERO, how[2]]), "pivot", how[1])
		body(StaticBody3D.new(), "Deck", box(Vector3(2, 0.2, 2)), Vector3(1.5, 0, 0), Vector3.ZERO, pivot)
		var side := -1.0 if how[0] == "mirrored" else 1.0
		watch(script(_node("Eye", [Vector3(2.4 * side, 3, 0.5), Vector3.ZERO, Vector3.ONE]), "seer", {"how": "all"}), "hit at")
		watch(walker(Vector3(1.5 * side * (2.0 if how[0] == "scaled" else 1.0), 0.15, 0)), "place floor")
	for parent: String in ["turned", "scaled"]:
		scenario("character_under_%s" % parent, 1.5, "A character under a %s node walks." % parent)
		ground()
		var under := _node("Under", PARENTS[parent])
		var hero := walker(Vector3(0, 0.05, 0), {"run": Vector3(2, 0, 0)})
		hero.reparent(under, false)
		watch(hero, "place floor")
		scenario("body_under_%s" % parent, 1.5, "A RigidBody3D under a %s node falls." % parent, SOFT)
		ground()
		watch(body(RigidBody3D.new(), "Body", box(Vector3.ONE), Vector3(0, 2, 0), Vector3.ZERO, _node("Under", PARENTS[parent])), "place turn")
	scenario("area_under_a_node", 1.5, "An area under a node that goes hears a floor's box as it comes over it.")
	body(StaticBody3D.new(), "Box", box(Vector3.ONE), Vector3(2, 0, 0))
	var arm := script(_node("Arm", [Vector3.ZERO, Vector3.ZERO, Vector3.ONE]), "pivot", {"way": Vector3(3, 0, 0)})
	watch(script(body(Area3D.new(), "Area", box(Vector3(0.5, 0.5, 0.5)), Vector3(0, 0, 0.3), Vector3.ZERO, arm), "sensor"), "came went")
	for turned in [0, 90]:
		scenario("shape_scaled%s" % ("_and_turned" if turned else ""), 1.5, "A body whose CollisionShape3D is scaled by 2 along y%s lands on a floor." % (" and turned by 90 degrees" if turned else ""), SOFT)
		ground()
		var made := body(RigidBody3D.new(), "Body", box(Vector3.ONE), Vector3(0, 2, 0))
		(made.get_child(0) as CollisionShape3D).scale = Vector3(1, 2, 1)
		(made.get_child(0) as CollisionShape3D).rotation_degrees = Vector3(0, 0, turned)
		watch(made, "place")
