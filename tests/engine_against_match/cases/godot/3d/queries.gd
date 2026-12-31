## Rays and shapes asked from simulated code, and areas
extends "res://harness/cases_3d.gd"


func _eye(at: Vector3, values: Dictionary, turned := Vector3.ZERO, file := "seer") -> Node3D:
	var eye := add(Node3D.new(), "Eye") as Node3D
	eye.position = at
	eye.rotation_degrees = turned
	return script(eye, file, values)


func _area(at: Vector3, shape: Shape3D, values := {}, name := "Area") -> Area3D:
	return script(body(Area3D.new(), name, shape, at), "sensor", values)


func _thrown(at: Vector3, speed: Vector3, name := "Ball") -> RigidBody3D:
	var made := body(RigidBody3D.new(), name, ball(0.3), at) as RigidBody3D
	made.gravity_scale = 0.0
	made.linear_velocity = speed
	return made


func cases() -> void:
	var mesh := ConcavePolygonShape3D.new()
	mesh.set_faces(PackedVector3Array([Vector3(-1, 0, -1), Vector3(1, 0, -1), Vector3(1, 0, 1), Vector3(-1, 0, -1), Vector3(1, 0, 1), Vector3(-1, 0, 1)]))
	for shape: Array in [["box", box(Vector3.ONE)], ["ball", ball(0.7)], ["capsule", capsule(0.4, 1.8)], ["mesh", mesh]]:
		scenario("ray_over_%s" % shape[0], 2.0, "A ray that goes over a turned %s: where it hits, and the normal there." % shape[0], {"place": {"within": 0.01}, "number": {"within": 0.05, "ticks": 1}})
		after(0.05)
		body(StaticBody3D.new(), "Thing", shape[1], Vector3.ZERO, Vector3(20, 30, 40))
		watch(_eye(Vector3(-1.5, 2, 0.05), {"how": "all", "way": Vector3(1.5, 0, 0)}), "hit at normal")
	scenario("ray_of_a_turned_node", 1.0, "A ray cast along a node that is turned.")
	after(0.05)
	ground()
	watch(_eye(Vector3(0, 2, 0), {"how": "all", "way": Vector3(1, 0, 0)}, Vector3(0, 0, 30)), "hit at normal")
	for how in ["all", "inside"]:
		scenario("ray_from_inside_%s" % how, 0.2, "A ray that starts in a box, with hit_from_inside %s." % ("on" if how == "inside" else "off"))
		after(0.05)
		body(StaticBody3D.new(), "Box", box(Vector3.ONE), Vector3.ZERO)
		watch(_eye(Vector3.ZERO, {"how": how}), "hit at normal")
	for how in ["all", "areas_too"]:
		scenario("ray_at_an_area_%s" % how, 0.2, "A ray at an area over a floor (%s)." % how)
		after(0.05)
		ground()
		_area(Vector3(0, 1, 0), box(Vector3.ONE))
		watch(_eye(Vector3(0, 3, 0), {"how": how}), "hit at")
	scenario("ray_at_what_moves", 2.0, "A ray at a platform that goes under it.")
	after(0.05)
	script(body(AnimatableBody3D.new(), "Platform", box(Vector3(1, 1, 1)), Vector3(-2, 0, 0)), "mover", {"way": Vector3(2, 0, 0)})
	watch(_eye(Vector3(0, 2, 0), {"how": "all"}), "hit at")
	scenario("ray_on_the_first_tick", 0.2, "A ray cast in a scene's first tick, at a floor.")
	ground()
	watch(_eye(Vector3(0, 2, 0), {"how": "all"}), "hit at")
	for under in [false, true]:
		scenario("raycast_node%s" % ("_turned" if under else ""), 2.0, "A RayCast3D under a node that goes over two boxes%s." % (" and turns" if under else ""))
		after(0.05)
		body(StaticBody3D.new(), "Box", box(Vector3(1, 1, 3)), Vector3(1, 0, 0))
		body(StaticBody3D.new(), "Box2", box(Vector3(1, 0.4, 3)), Vector3(3, 0, 0))
		var eye := add(Node3D.new(), "Eye") as Node3D
		eye.position = Vector3(0, 2, 0)
		var ray := add(RayCast3D.new(), "Ray", eye) as RayCast3D
		ray.target_position = Vector3(0.3, -4, 0)
		watch(script(eye, "watcher", {"way": Vector3(2, 0, 0), "turn": 1.0 if under else 0.0}), "hit at normal")
	for shape in ["ball", "box", "capsule", "layer_2", "areas"]:
		scenario("shape_query_%s" % shape, 2.0, "A shape (%s) that goes past three bodies and an area: how many it overlaps, and how far it falls." % shape)
		after(0.05)
		for i in 3:
			body(StaticBody3D.new(), "Box%d" % i, box(Vector3(0.6, 0.6, 0.6)), Vector3(i * 0.8, 0, 0)).collision_layer = 3 if i == 1 else 1
		_area(Vector3(3, 0, 0), box(Vector3.ONE))
		watch(_eye(Vector3(-2, 0.5, 0), {"shape": shape, "size": 0.8, "way": Vector3(2.5, 0, 0)}, Vector3.ZERO, "prober"), "found")
		scenario("shape_cast_%s" % shape, 1.0, "How far a shape (%s) goes down to a floor and a box on it." % shape, {"number": {"within": 0.01, "ticks": 1}})
		after(0.05)
		ground().collision_layer = 3
		body(StaticBody3D.new(), "Box", box(Vector3(1, 1, 1)), Vector3(1, 0.5, 0))
		if shape != "areas":
			watch(_eye(Vector3(-1, 4, 0), {"shape": shape, "size": 0.8, "way": Vector3(2, 0, 0), "motion": Vector3(0, -5, 0)}, Vector3.ZERO, "prober"), "free")
		else:
			watch(_eye(Vector3(-1, 4, 0), {"shape": shape}, Vector3.ZERO, "prober"), "found")
	scenario("tests_its_move", 1.5, "A body that comes down at 2 m/s asks test_move and move_and_collide (test_only) what is under it.")
	ground()
	var asks := script(body(RigidBody3D.new(), "Body", box(Vector3.ONE), Vector3(0, 3, 0)), "prodder", {"motion": Vector3(0, -1.5, 0)}) as RigidBody3D
	asks.gravity_scale = 0.0
	asks.linear_velocity = Vector3(0, -2, 0)
	watch(asks, "blocked room met")

	scenario("area_counts", 1.5, "A body goes through an area.")
	watch(_area(Vector3.ZERO, box(Vector3.ONE)), "came went")
	_thrown(Vector3(-2, 0, 0), Vector3(4, 0, 0))
	scenario("area_starts_with_one", 1.0, "A body is in an area as the scene begins, and leaves it.")
	watch(_area(Vector3.ZERO, box(Vector3.ONE)), "came went")
	_thrown(Vector3.ZERO, Vector3(2, 0, 0))
	scenario("area_goes_over_floor", 1.5, "An area that goes down into a floor hears it, a StaticBody3D.")
	ground()
	watch(_area(Vector3(0, 1.5, 0), box(Vector3.ONE), {"way": Vector3(0, -1, 0)}), "came went")
	scenario("area_and_character", 1.5, "A character walks through an area.")
	ground()
	watch(_area(Vector3(1.5, 1, 0), box(Vector3.ONE)), "came went")
	walker(Vector3(0, 0.05, 0), {"run": Vector3(3, 0, 0)})
	scenario("area_and_platform", 1.5, "A platform goes through an area.")
	watch(_area(Vector3.ZERO, box(Vector3.ONE)), "came went")
	script(body(AnimatableBody3D.new(), "Platform", box(Vector3.ONE), Vector3(-2, 0, 0)), "mover", {"way": Vector3(3, 0, 0)})
	scenario("area_and_area", 1.0, "An area goes through another: neither is a body.")
	watch(_area(Vector3.ZERO, box(Vector3.ONE)), "came went")
	watch(_area(Vector3(-2, 0, 0), box(Vector3.ONE), {"way": Vector3(4, 0, 0)}, "Other"), "came went")
	scenario("area_with_two_shapes", 1.5, "A body goes through an area of two shapes that overlap: it comes once.")
	hold(watched(_area(Vector3.ZERO, box(Vector3.ONE))), box(Vector3.ONE), Vector3(0.7, 0, 0))
	_thrown(Vector3(-2, 0, 0), Vector3(4, 0, 0))
	scenario("area_and_body_of_two_shapes", 1.5, "A body of two shapes goes through an area: it comes once.")
	watched(_area(Vector3.ZERO, box(Vector3.ONE)))
	hold(_thrown(Vector3(-2, 0, 0), Vector3(4, 0, 0)), ball(0.3), Vector3(-0.4, 0, 0))
	scenario("area_monitoring_off", 1.0, "A body goes through an area whose Monitoring is off.")
	watched(_area(Vector3.ZERO, box(Vector3.ONE))).monitoring = false
	_thrown(Vector3(-2, 0, 0), Vector3(5, 0, 0))
	scenario("area_monitoring_turned", 1.5, "A ball is in an area that turns its Monitoring on, and off again.")
	var listens := script(body(Area3D.new(), "Area", box(Vector3.ONE), Vector3.ZERO), "listener", {"on_at": 20, "off_at": 50}) as Area3D
	watched(listens).monitoring = false
	_thrown(Vector3.ZERO, Vector3.ZERO)
	scenario("area_disabled_shape", 1.0, "A body goes through an area whose shape is disabled.")
	(watched(_area(Vector3.ZERO, box(Vector3.ONE))).get_child(0) as CollisionShape3D).disabled = true
	_thrown(Vector3(-2, 0, 0), Vector3(5, 0, 0))
	scenario("area_two_bodies", 1.5, "Two bodies go through an area, one after the other.")
	watch(_area(Vector3.ZERO, box(Vector3.ONE)), "came went")
	_thrown(Vector3(-2, 0, 0), Vector3(4, 0, 0))
	_thrown(Vector3(-3.5, 0, 0), Vector3(4, 0, 0), "Ball2")
	scenario("area_gravity", 1.0, "A ball in an area whose Gravity Space Override is Replace, with a gravity of 2.")
	var area := _area(Vector3.ZERO, box(Vector3(9, 9, 9)))
	area.gravity_space_override = Area3D.SPACE_OVERRIDE_REPLACE
	area.gravity = 2.0
	var ball_ := _thrown(Vector3.ZERO, Vector3.ZERO)
	ball_.gravity_scale = 1.0
	watch(ball_, "place")


func watched(area: Area3D) -> Area3D:
	watch(area, "came went")
	return area
