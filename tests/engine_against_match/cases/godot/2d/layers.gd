## Who meets whom: every way a body's layer and mask go with a floor's, by the kind of body
extends "res://harness/cases_2d.gd"


func cases() -> void:
	for mask in [0, 1, 2]:
		for layer in [1, 2]:
			for floor_mask in [0, 1]:
				var its := "%d_%d_%d" % [mask, layer, floor_mask]
				var says := "of layer 1 and mask %d over a floor of layer %d and mask %d." % [mask, layer, floor_mask]
				scenario("body_on_%s" % its, 1.0, "A RigidBody2D " + says, SOFT)
				_layers(ground(), layer, floor_mask)
				watch(_layers(body(RigidBody2D.new(), "Body", ball(25), Vector2(0, -60)), 1, mask), "place")
				scenario("character_on_%s" % its, 0.7, "A CharacterBody2D " + says)
				_layers(ground(), layer, floor_mask)
				watch(_layers(walker(Vector2(0, -10)), 1, mask), "place floor")
				scenario("body_at_door_%s" % its, 1.0, "A RigidBody2D of layer 1 and mask %d that an AnimatableBody2D of layer %d and mask %d goes at." % [mask, layer, floor_mask], {"place": {"within": 10.0, "ticks": 2}})
				_layers(script(body(AnimatableBody2D.new(), "Door", box(Vector2(50, 50)), Vector2(-80, 0)), "mover", {"way": Vector2(150, 0)}), layer, floor_mask)
				watch(_layers(_floating(Vector2.ZERO), 1, mask), "place")
	for one in [[1, 0], [1, 1], [1, 2], [2, 0], [2, 1], [2, 2]]:
		for other_mask in [0, 1]:
			scenario("bodies_meet_%d_%d_%d" % [one[1], one[0], other_mask], 1.0, "A ball of layer 1 and mask %d thrown at one of layer %d and mask %d." % [one[1], one[0], other_mask], {"place": {"within": 10.0, "ticks": 2}})
			var ball_ := _layers(_floating(Vector2(-150, 0)), 1, one[1]) as RigidBody2D
			ball_.linear_velocity = Vector2(400, 0)
			watch(ball_, "place")
			watch(_layers(_floating(Vector2.ZERO, "Other"), one[0], other_mask), "place")
	for mask in [0, 1, 2]:
		for layer in [1, 2]:
			scenario("area_hears_%d_%d" % [mask, layer], 1.0, "An Area2D of mask %d that a body of layer %d goes through." % [mask, layer])
			watch(_layers(script(body(Area2D.new(), "Area", box(Vector2(50, 50)), Vector2.ZERO), "sensor"), 1, mask), "came went")
			(_layers(_floating(Vector2(-150, 0)), layer, 0) as RigidBody2D).linear_velocity = Vector2(400, 0)
	for how in ["layer_1", "layer_2", "all"]:
		for layer in [1, 2, 3]:
			scenario("ray_%s_at_%d" % [how, layer], 0.2, "A ray with the mask %s at a box whose layers are %s." % [how, ["", "1", "2", "1 and 2"][layer]])
			after(0.05)
			_layers(body(StaticBody2D.new(), "Box", box(Vector2(50, 50)), Vector2(0, 200)), layer, 0)
			watch(script(add(Node2D.new(), "Eye"), "seer", {"how": how}), "hit at")


func _floating(at: Vector2, name := "Body") -> RigidBody2D:
	var made_ := body(RigidBody2D.new(), name, ball(25), at) as RigidBody2D
	made_.gravity_scale = 0.0
	return made_


func _layers(of: CollisionObject2D, layer: int, mask: int) -> CollisionObject2D:
	of.collision_layer = layer
	of.collision_mask = mask
	return of
