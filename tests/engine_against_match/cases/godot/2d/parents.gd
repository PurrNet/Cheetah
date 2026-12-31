## Nodes under nodes that are moved, turned, scaled and mirrored, and what stands on them
extends "res://harness/cases_2d.gd"

# A parent as scenes have them: where it is, how it's turned (degrees) and scaled
const PARENTS := {
	"plain": [Vector2.ZERO, 0.0, Vector2.ONE],
	"turned": [Vector2(100, 200), 60.0, Vector2.ONE],
	"scaled": [Vector2(100, 200), 60.0, Vector2(2, 2)],
	"uneven": [Vector2(100, 200), 0.0, Vector2(3, 1)],
	"mirrored": [Vector2(100, 200), 60.0, Vector2(-1, 1)],
}
# How a node moves itself, and by how much: `amount`, `spin`
const WAYS := {
	"position": [Vector2(50, 25), 0.0], "global_position": [Vector2(50, 25), 0.0], "translate": [Vector2(50, 25), 0.0],
	"rotate": [Vector2.ZERO, 2.0], "rotation": [Vector2.ZERO, 2.0], "global_rotation": [Vector2.ZERO, 2.0],
	"look_at": [Vector2.ZERO, 0.0], "forward": [Vector2(100, 0), 0.0], "global_forward": [Vector2(100, 0), 0.0]}
const NEAR := {"turn": {"within": 0.5}, "place": {"within": 0.5}, "number": {"within": 0.5}}


func _node(name: String, how: Array, under: Node = null) -> Node2D:
	var node := add(Node2D.new(), name, under) as Node2D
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
	var by: Array[Vector2] = []
	for tick in 60:
		var way := random.randi() % 21
		ways.append(way if not uneven or not way in [5, 6, 7, 9, 16] else 3)
		by.append(Vector2(random.randf_range(-30, 30), random.randf_range(-30, 30)))
	return {"ways": ways, "by": by}


func cases() -> void:
	for parent: String in PARENTS:
		for how: String in WAYS if parent != "uneven" else ["position", "global_position", "rotate", "look_at"]:
			scenario("%s_under_%s" % [how, parent], 0.5, "A node under a %s parent moves itself by `%s`." % [parent, how], NEAR)
			var goal := _node("Goal", [Vector2(400, -100), 0.0, Vector2.ONE])
			var child := _node("Child", [Vector2(50, 50), 20.0, Vector2.ONE], _node("Parent", PARENTS[parent]))
			watch(script(child, "roamer", {"how": how, "amount": WAYS[how][0], "spin": WAYS[how][1], "goal": goal if how == "look_at" else null}), "place turn size there")
	scenario("to_global_of_a_node", 0.2, "A turned node asks where a point of its own is by `to_global`.", NEAR)
	watch(script(_node("Child", [Vector2(50, 50), 20.0, Vector2.ONE]), "locator"), "there")
	scenario("global_translate_of_a_node", 0.5, "A turned node moves itself by `global_translate`.", NEAR)
	watch(script(_node("Child", [Vector2(50, 50), 20.0, Vector2.ONE]), "shifter"), "place")
	scenario("goes_along_transform_x", 0.5, "A turned node goes the way it looks, by `transform.x`.", NEAR)
	watch(script(_node("Child", [Vector2(50, 50), 20.0, Vector2.ONE]), "rocket"), "place")

	for parent: String in ["plain", "turned", "scaled", "mirrored"]:
		scenario("turret_under_%s" % parent, 1.0, "A node turns, and its child and grandchild go with it, under a %s parent." % parent, NEAR)
		var base := script(_node("Base", [Vector2(0, -50), 0.0, Vector2.ONE], _node("Parent", PARENTS[parent])), "pivot", {"turn": 1.5})
		var gun := script(_node("Gun", [Vector2(25, -25), 0.0, Vector2.ONE], base), "pivot", {"turn": 1.0})
		var tip := _node("Tip", [Vector2(100, 0), 90.0, Vector2.ONE], gun)
		watch(gun, "place turn")
		watch(script(tip, "pivot"), "place turn size")
	scenario("grows", 1.0, "A node grows, and its child with it.")
	var growing := script(_node("Growing", [Vector2.ZERO, 45.0, Vector2.ONE]), "pivot", {"grow": Vector2(1, 0.5)})
	watch(growing, "size")
	watch(script(_node("Child", [Vector2(50, 0), 0.0, Vector2.ONE], growing), "pivot"), "place size")
	scenario("flips", 0.5, "A node whose own scale is mirrored along x moves and turns, with a child.", NEAR)
	var flipped := script(_node("Flipped", [Vector2(20, 0), 30.0, Vector2(-1, 1)]), "pivot", {"way": Vector2(50, 0), "turn": 1.0})
	watch(flipped, "place turn size")
	watch(script(_node("Child", [Vector2(50, 0), 0.0, Vector2.ONE], flipped), "pivot"), "place")

	for parent: String in PARENTS:
		scenario("shuttle_under_%s" % parent, 1.0, "A node goes to and fro under a %s parent, and turns back once it's there." % parent, NEAR)
		watch(script(_node("Child", [Vector2(50, 50), 20.0, Vector2.ONE], _node("Parent", PARENTS[parent])), "shuttle"), "place turn size at turns sized")
	# What a call gives is worked out before the place is read, or after, as in Godot: on a plain node too
	for parent: String in PARENTS:
		for i in 4:
			scenario("shoved_first_under_%s_%d" % [parent, i + 1], 1.1, "A node under a %s parent moves and turns itself and a friend by what calls give that move or turn them first, 60 random ways." % parent, {"turn": {"within": 0.5, "ticks": 0}, "place": {"within": 0.1, "ticks": 0}, "number": {"within": 0.1, "ticks": 0}})
			var under := _node("Parent", PARENTS[parent])
			var friend := script(_node("Friend", [Vector2(20, 90), 50.0, Vector2.ONE], under), "shover")
			watch(script(_node("Child", [Vector2(50, 50), 20.0, Vector2.ONE], under), "shover", _shoves(i + 1, parent == "uneven").merged({"friend": friend})), "place turn own angle its_own its_angle")
			watch(friend, "place turn")

	# From a plain node, which the match doesn't have, to one it has and on to the next; and what's made beside one that's on it
	for parent: String in PARENTS:
		for keep: bool in [true, false]:
			scenario("hops_%s_from_%s" % ["keeping" if keep else "along", parent], 0.6, "A node under a %s parent goes to another by `reparent(node, %s)`, and to a third." % [parent, keep], NEAR)
			var first := script(_node("First", [Vector2(-100, 0), 45.0, Vector2.ONE]), "pivot", {"way": Vector2(50, 0)})
			var then := script(_node("Then", [Vector2(0, -200), 0.0, Vector2(2, 2)]), "pivot")
			watch(script(_node("Child", [Vector2(50, 50), 20.0, Vector2.ONE], _node("Parent", PARENTS[parent])), "hopper", {"first": first, "then": then, "keep": keep}), "place turn size at")
		for beside: bool in [true, false]:
			scenario("makes_%s_under_%s" % ["beside" if beside else "in_its_parent", parent], 0.5, "A node under a %s parent makes a scene by `%s`." % [parent, "add_sibling" if beside else "get_parent().add_child"], NEAR)
			watch(script(_node("Child", [Vector2(50, 50), 20.0, Vector2.ONE], _node("Parent", PARENTS[parent])), "hatcher", {"beside": beside}), "place at on its_at its_on")

	# A floor under a node that goes, turns, grows or is mirrored: where it is, by a ray and by a character on it
	for how: Array in [["goes", {"way": Vector2(50, 0)}, Vector2.ONE], ["turns", {"turn": 0.3}, Vector2.ONE], ["scaled", {"way": Vector2(50, 0)}, Vector2(2, 1)],
			["mirrored", {"way": Vector2(50, 0)}, Vector2(-1, 1)], ["grows", {"grow": Vector2(0.5, 0)}, Vector2.ONE]]:
		scenario("deck_that_%s" % how[0], 1.5, "A StaticBody2D 100 px beside the middle of a node (%s), with a ray and a character over it." % how[0], {"place": {"within": 5.0}, "flag": {"ticks": 3}})
		after(0.4)
		var pivot := script(_node("Pivot", [Vector2.ZERO, 0.0, how[2]]), "pivot", how[1])
		body(StaticBody2D.new(), "Deck", box(Vector2(120, 20)), Vector2(100, 0), 0.0, pivot)
		var side := -1.0 if how[0] == "mirrored" else 1.0
		watch(script(_node("Eye", [Vector2(155 * side, -200), 0.0, Vector2.ONE]), "seer", {"how": "all"}), "hit at")
		watch(walker(Vector2(100 * side * (2.0 if how[0] == "scaled" else 1.0), -13)), "place floor")
	for parent: String in ["turned", "scaled"]:
		scenario("character_under_%s" % parent, 1.5, "A character under a %s node walks." % parent)
		ground()
		var under := _node("Under", [Vector2(100, -100), PARENTS[parent][1], PARENTS[parent][2]])
		var hero := walker(Vector2(0, -3), {"run": 100.0})
		hero.reparent(under, false)
		watch(hero, "place floor")
		scenario("body_under_%s" % parent, 1.5, "A RigidBody2D under a %s node falls." % parent, SOFT)
		ground()
		watch(body(RigidBody2D.new(), "Body", ball(25), Vector2(0, -50), 0.0, _node("Under", [Vector2(100, -200), PARENTS[parent][1], PARENTS[parent][2]])), "place")
	scenario("area_under_a_node", 1.5, "An area under a node that goes hears a box as it comes over it.")
	body(StaticBody2D.new(), "Box", box(Vector2(50, 50)), Vector2(100, 0))
	var arm := script(_node("Arm", [Vector2.ZERO, 0.0, Vector2.ONE]), "pivot", {"way": Vector2(150, 0)})
	watch(script(body(Area2D.new(), "Area", box(Vector2(25, 25)), Vector2(0, 15), 0.0, arm), "sensor"), "came went")
	for turned in [0, 90]:
		scenario("shape_scaled%s" % ("_and_turned" if turned else ""), 1.5, "A body whose CollisionShape2D is scaled by 2 along y%s lands on a floor." % (" and turned by 90 degrees" if turned else ""), SOFT)
		ground()
		var made_ := body(RigidBody2D.new(), "Body", box(Vector2(50, 50)), Vector2(0, -150))
		(made_.get_child(0) as CollisionShape2D).scale = Vector2(1, 2)
		(made_.get_child(0) as CollisionShape2D).rotation_degrees = turned
		watch(made_, "place")
