## A character on slopes
extends "res://harness/cases_3d.gd"


func cases() -> void:
	for degrees in [10, 20, 30, 40, 50, 60, 70, 80]:
		scenario("walks_at_slope_of_%d" % degrees, 3.0, "A character walks at 3 m/s from the floor into a slope of %d degrees (Floor Max Angle is 45)." % degrees)
		ground()
		ramp(Vector3(1.5, 0, 0), degrees)
		watch(walker(Vector3(0, 0.05, 0), {"run": Vector3(3, 0, 0)}), "place floor")
	scenario("ball_falls", 2.0, "A ball of 1 kg falls 3 m onto a floor.", SOFT)
	ground()
	watch(body(RigidBody3D.new(), "Ball", ball(0.5), Vector3(0, 3, 0)), "place")
