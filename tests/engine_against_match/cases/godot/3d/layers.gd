## Who meets whom: every way a body's layer and mask go with a floor's, by the kind of body
extends "res://harness/cases_3d.gd"


func cases() -> void:
	for mask in [0, 1, 2]:
		for layer in [1, 2]:
			for floor_mask in [0, 1]:
				var its := "%d_%d_%d" % [mask, layer, floor_mask]
				var says := "of layer 1 and mask %d over a floor of layer %d and mask %d." % [mask, layer, floor_mask]
				scenario("body_on_%s" % its, 1.0, "A RigidBody3D " + says, SOFT)
				_layers(ground(), layer, floor_mask)
				watch(_layers(body(RigidBody3D.new(), "Body", ball(0.5), Vector3(0, 1, 0)), 1, mask), "place")
				scenario("character_on_%s" % its, 0.7, "A CharacterBody3D " + says)
				_layers(ground(), layer, floor_mask)
				watch(_layers(walker(Vector3(0, 0.1, 0)), 1, mask), "place floor")
				scenario("body_at_door_%s" % its, 1.0, "A RigidBody3D of layer 1 and mask %d that an AnimatableBody3D of layer %d and mask %d goes at." % [mask, layer, floor_mask], {"place": {"within": 0.1, "ticks": 2}})
				_layers(script(body(AnimatableBody3D.new(), "Door", box(Vector3.ONE), Vector3(-1.5, 0, 0)), "mover", {"way": Vector3(2, 0, 0)}), layer, floor_mask)
				watch(_layers(_floating(Vector3.ZERO), 1, mask), "place")
	for one in [[1, 0], [1, 1], [1, 2], [2, 0], [2, 1], [2, 2]]:
		for other_mask in [0, 1]:
			scenario("bodies_meet_%d_%d_%d" % [one[1], one[0], other_mask], 1.0, "A ball of layer 1 and mask %d thrown at one of layer %d and mask %d." % [one[1], one[0], other_mask], {"place": {"within": 0.1, "ticks": 2}})
			var ball_ := _layers(_floating(Vector3(-2, 0, 0)), 1, one[1]) as RigidBody3D
			ball_.linear_velocity = Vector3(4, 0, 0)
			watch(ball_, "place")
			watch(_layers(_floating(Vector3.ZERO, "Other"), one[0], other_mask), "place")
	for mask in [0, 1, 2]:
		for layer in [1, 2]:
			scenario("area_hears_%d_%d" % [mask, layer], 1.0, "An Area3D of mask %d that a body of layer %d goes through." % [mask, layer])
			watch(_layers(script(body(Area3D.new(), "Area", box(Vector3.ONE), Vector3.ZERO), "sensor"), 1, mask), "came went")
			(_layers(_floating(Vector3(-2, 0, 0)), layer, 0) as RigidBody3D).linear_velocity = Vector3(5, 0, 0)
	for how in ["layer_1", "layer_2", "all"]:
		for layer in [1, 2, 3]:
			scenario("ray_%s_at_%d" % [how, layer], 0.2, "A ray with the mask %s at a box whose layers are %s." % [how, ["", "1", "2", "1 and 2"][layer]])
			after(0.05)
			_layers(body(StaticBody3D.new(), "Box", box(Vector3.ONE), Vector3(0, -2, 0)), layer, 0)
			watch(script(add(Node3D.new(), "Eye"), "seer", {"how": how}), "hit at")


func _floating(at: Vector3, name := "Body") -> RigidBody3D:
	var made := body(RigidBody3D.new(), name, ball(0.5), at) as RigidBody3D
	made.gravity_scale = 0.0
	return made


func _layers(of: CollisionObject3D, layer: int, mask: int) -> CollisionObject3D:
	of.collision_layer = layer
	of.collision_mask = mask
	return of
