## Rays and shapes asked from simulated code, and areas
extends "res://harness/cases_2d.gd"


func _eye(at: Vector2, values: Dictionary, turned := 0.0, file := "seer") -> Node2D:
	var eye := add(Node2D.new(), "Eye") as Node2D
	eye.position = at
	eye.rotation_degrees = turned
	return script(eye, file, values)


func _area(at: Vector2, shape: Shape2D, values := {}, name := "Area") -> Area2D:
	return script(body(Area2D.new(), name, shape, at), "sensor", values)


func _thrown(at: Vector2, speed: Vector2, name := "Ball") -> RigidBody2D:
	var made_ := body(RigidBody2D.new(), name, ball(15), at) as RigidBody2D
	made_.gravity_scale = 0.0
	made_.linear_velocity = speed
	return made_


func cases() -> void:
	_rays()
	_shapes()
	_areas()


func _rays() -> void:
	var hull := ConvexPolygonShape2D.new()
	hull.points = PackedVector2Array([Vector2(-50, 20), Vector2(50, 20), Vector2(0, -40)])
	var line := SegmentShape2D.new()
	line.a = Vector2(-60, 0)
	line.b = Vector2(60, 0)
	for shape: Array in [["box", box(BOX)], ["ball", ball(35)], ["capsule", capsule(20, 90)], ["polygon", hull], ["segment", line]]:
		scenario("ray_over_%s" % shape[0], 2.0, "A ray that goes over a turned %s: where it hits, and the normal there." % shape[0], {"place": {"within": 0.5}, "number": {"within": 0.05, "ticks": 1}})
		after(0.05)
		body(StaticBody2D.new(), "Thing", shape[1], Vector2.ZERO, 40)
		watch(_eye(Vector2(-74.6, -100), {"how": "all", "way": Vector2(75, 0)}), "hit at normal")
	scenario("ray_of_a_turned_node", 1.0, "A ray cast along a node that is turned.")
	after(0.05)
	ground()
	watch(_eye(Vector2(0, -100), {"how": "all", "way": Vector2(50, 0)}, 30), "hit at normal")
	for how in ["all", "inside"]:
		scenario("ray_from_inside_%s" % how, 0.2, "A ray that starts in a box, with hit_from_inside %s." % ("on" if how == "inside" else "off"))
		after(0.05)
		body(StaticBody2D.new(), "Box", box(BOX), Vector2.ZERO)
		watch(_eye(Vector2.ZERO, {"how": how}), "hit at normal")
	for how in ["all", "areas_too"]:
		scenario("ray_at_an_area_%s" % how, 0.2, "A ray at an area over a floor (%s)." % how)
		after(0.05)
		ground()
		_area(Vector2(0, -50), box(BOX))
		watch(_eye(Vector2(0, -150), {"how": how}), "hit at")
	scenario("ray_at_what_moves", 2.0, "A ray at a platform that goes under it.")
	after(0.05)
	script(body(AnimatableBody2D.new(), "Platform", box(BOX), Vector2(-100, 0)), "mover", {"way": Vector2(100, 0)})
	watch(_eye(Vector2(0, -100), {"how": "all"}), "hit at")
	scenario("ray_at_a_one_way_platform", 0.2, "A ray that goes up at a one-way platform.")
	after(0.05)
	(body(StaticBody2D.new(), "Through", box(BOX), Vector2.ZERO).get_child(0) as CollisionShape2D).one_way_collision = true
	watch(_eye(Vector2(0, 100), {"how": "all", "to": Vector2(0, -500)}), "hit at")
	scenario("ray_on_the_first_tick", 0.2, "A ray cast in a scene's first tick, at a floor.")
	ground()
	watch(_eye(Vector2(0, -100), {"how": "all"}), "hit at")
	for turned in [false, true]:
		scenario("raycast_node%s" % ("_turned" if turned else ""), 2.0, "A RayCast2D under a node that goes over two boxes%s." % (" and turns" if turned else ""))
		after(0.05)
		body(StaticBody2D.new(), "Box", box(Vector2(50, 50)), Vector2(50, 0))
		body(StaticBody2D.new(), "Box2", box(Vector2(50, 20)), Vector2(150, 0))
		var eye := add(Node2D.new(), "Eye") as Node2D
		eye.position = Vector2(0, -100)
		var ray := add(RayCast2D.new(), "Ray", eye) as RayCast2D
		ray.target_position = Vector2(15, 200)
		watch(script(eye, "watcher", {"way": Vector2(100, 0), "turn": 1.0 if turned else 0.0}), "hit at normal")


const BOX := Vector2(50, 50)


func _shapes() -> void:
	for shape in ["ball", "box", "capsule", "layer_2", "areas"]:
		scenario("shape_query_%s" % shape, 2.0, "A shape (%s) that goes past three bodies and an area: how many it overlaps." % shape)
		after(0.05)
		for i in 3:
			body(StaticBody2D.new(), "Box%d" % i, box(Vector2(30, 30)), Vector2(i * 40, 0)).collision_layer = 3 if i == 1 else 1
		_area(Vector2(150, 0), box(BOX))
		watch(_eye(Vector2(-100, -25), {"shape": shape, "size": 40.0, "way": Vector2(125, 0)}, 0.0, "prober"), "found")
		scenario("shape_cast_%s" % shape, 1.0, "How far a shape (%s) goes down to a floor and a box on it." % shape, {"number": {"within": 0.01, "ticks": 1}})
		after(0.05)
		ground().collision_layer = 3
		body(StaticBody2D.new(), "Box", box(BOX), Vector2(50, -25))
		watch(_eye(Vector2(-50, -200), {"shape": shape, "size": 40.0, "way": Vector2(100, 0), "motion": Vector2(0, 250)}, 0.0, "prober"), "free" if shape != "areas" else "found")
	scenario("tests_its_move", 1.5, "A body that comes down at 100 px/s asks test_move and move_and_collide (test_only) what is under it.")
	ground()
	var asks := script(body(RigidBody2D.new(), "Body", box(BOX), Vector2(0, -150)), "prodder", {"motion": Vector2(0, 75)}) as RigidBody2D
	asks.gravity_scale = 0.0
	asks.linear_velocity = Vector2(0, 100)
	watch(asks, "blocked room met")


func _areas() -> void:
	scenario("area_counts", 1.5, "A body goes through an area.")
	watched(_area(Vector2.ZERO, box(BOX)))
	_thrown(Vector2(-100, 0), Vector2(200, 0))
	scenario("area_starts_with_one", 1.0, "A body is in an area as the scene begins, and leaves it.")
	watched(_area(Vector2.ZERO, box(BOX)))
	_thrown(Vector2.ZERO, Vector2(100, 0))
	scenario("area_goes_over_floor", 1.5, "An area that goes down into a floor hears it, a StaticBody2D.")
	ground()
	watched(_area(Vector2(0, -75), box(BOX), {"way": Vector2(0, 50)}))
	scenario("area_and_character", 1.5, "A character walks through an area.")
	ground()
	watched(_area(Vector2(100, -50), box(BOX)))
	walker(Vector2(0, -3), {"run": 200.0})
	scenario("area_and_platform", 1.5, "A platform goes through an area.")
	watched(_area(Vector2.ZERO, box(BOX)))
	script(body(AnimatableBody2D.new(), "Platform", box(BOX), Vector2(-100, 0)), "mover", {"way": Vector2(150, 0)})
	scenario("area_and_area", 1.0, "An area goes through another: neither is a body.")
	watched(_area(Vector2.ZERO, box(BOX)))
	watched(_area(Vector2(-100, 0), box(BOX), {"way": Vector2(200, 0)}, "Other"))
	scenario("area_with_two_shapes", 1.5, "A body goes through an area of two shapes that overlap: it comes once.")
	hold(watched(_area(Vector2.ZERO, box(BOX))), box(BOX), Vector2(35, 0))
	_thrown(Vector2(-100, 0), Vector2(200, 0))
	scenario("area_and_body_of_two_shapes", 1.5, "A body of two shapes goes through an area: it comes once.")
	watched(_area(Vector2.ZERO, box(BOX)))
	hold(_thrown(Vector2(-100, 0), Vector2(200, 0)), ball(15), Vector2(-20, 0))
	scenario("area_monitoring_off", 1.0, "A body goes through an area whose Monitoring is off.")
	watched(_area(Vector2.ZERO, box(BOX))).monitoring = false
	_thrown(Vector2(-100, 0), Vector2(250, 0))
	scenario("area_monitoring_turned", 1.5, "A ball is in an area that turns its Monitoring on, and off again.")
	var listens := script(body(Area2D.new(), "Area", box(BOX), Vector2.ZERO), "listener", {"on_at": 20, "off_at": 50}) as Area2D
	watched(listens).monitoring = false
	_thrown(Vector2.ZERO, Vector2.ZERO)
	scenario("area_disabled_shape", 1.0, "A body goes through an area whose shape is disabled.")
	(watched(_area(Vector2.ZERO, box(BOX))).get_child(0) as CollisionShape2D).disabled = true
	_thrown(Vector2(-100, 0), Vector2(250, 0))
	scenario("area_two_bodies", 1.5, "Two bodies go through an area, one after the other.")
	watched(_area(Vector2.ZERO, box(BOX)))
	_thrown(Vector2(-100, 0), Vector2(200, 0))
	_thrown(Vector2(-175, 0), Vector2(200, 0), "Ball2")
	scenario("area_gravity", 1.0, "A ball in an area whose Gravity Space Override is Replace, with a gravity of 100.")
	var area := _area(Vector2.ZERO, box(Vector2(900, 900)))
	area.gravity_space_override = Area2D.SPACE_OVERRIDE_REPLACE
	area.gravity = 100.0
	var ball_ := _thrown(Vector2.ZERO, Vector2.ZERO)
	ball_.gravity_scale = 1.0
	watch(ball_, "place")


func watched(area: Area2D) -> Area2D:
	watch(area, "came went")
	return area
