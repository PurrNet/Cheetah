## A character on slopes
extends "res://harness/cases_3d.gd"


# A point of the ramp of `slope()`, `along` meters up it
static func _up(degrees: float, along: float) -> Vector3:
	return Vector3(cos(deg_to_rad(degrees)), sin(deg_to_rad(degrees)), 0) * along


# A character that starts on a ramp, `along` meters up it, a little off it
func _on(degrees: float, along: float, values := {}, file := "walker") -> CharacterBody3D:
	ramp(Vector3.ZERO, degrees)
	return walker(_up(degrees, along) + Vector3(0, 0.05 + 0.4 / cos(deg_to_rad(degrees)) - 0.4, 0), values, "Hero", file)


func cases() -> void:
	for degrees in [10, 20, 30, 40, 50, 60, 70, 80]:
		scenario("walks_at_slope_of_%d" % degrees, 3.0, "A character walks at 3 m/s from the floor into a slope of %d degrees (Floor Max Angle is 45)." % degrees)
		ground()
		ramp(Vector3(1.5, 0, 0), degrees)
		watch(walker(Vector3(0, 0.05, 0), {"run": Vector3(3, 0, 0)}), "place floor wall")
	for degrees in [10, 20, 30, 40]:
		scenario("stands_on_slope_of_%d" % degrees, 3.0, "A character stands still on a slope of %d degrees." % degrees)
		watch(_on(degrees, 10), "place floor")
	for degrees in [10, 25, 40]:
		scenario("walks_down_slope_of_%d" % degrees, 3.0, "A character walks at 3 m/s down a slope of %d degrees, kept on it by Floor Snap Length." % degrees, {"place": {"within": 0.1}})
		watch(_on(degrees, 20, {"run": Vector3(-3, 0, 0)}), "place floor")
	for degrees in [55, 70]:
		scenario("starts_on_slope_of_%d" % degrees, 1.3, "A character with no keys pressed starts on a slope of %d degrees, too steep to stand on, and slides down it." % degrees)
		ground()
		watch(_on(degrees, 8), "place floor wall")
	scenario("walks_across_slope", 3.0, "A character walks at 3 m/s across a slope of 30 degrees.")
	watch(_on(30, 10, {"run": Vector3(0, 0, 3)}), "place floor")
	scenario("stops_on_slope", 3.0, "A character walks up a slope of 25 degrees for a second and stops there.")
	watch(_on(25, 5, {"run": Vector3(3, 0, 0), "until": 60}), "place floor")
	scenario("jumps_on_slope", 3.0, "A character that walks up a slope of 20 degrees jumps after a second.")
	watch(_on(20, 5, {"run": Vector3(3, 0, 0), "jump": 60}), "place floor")

	scenario("stands_pulled", 3.0, "A character with gravity added on the floor too stands on a slope of 30 degrees (Stop On Slope is on).")
	watch(_on(30, 10, {"pulled": true}), "place floor")
	scenario("slides_with_stop_on_slope_off", 3.0, "A character with gravity added on the floor too, and Stop On Slope off, on a slope of 30 degrees.", {"place": {"within": 0.15}})
	var hero := _on(30, 10, {"pulled": true})
	hero.floor_stop_on_slope = false
	watch(hero, "place floor")
	for up in [true, false]:
		scenario("constant_speed_%s" % ("up" if up else "down"), 3.0, "A character with Constant Speed walks %s a slope of 35 degrees." % ("up" if up else "down"))
		hero = _on(35, 15, {"run": Vector3(3 if up else -3, 0, 0)})
		hero.floor_constant_speed = true
		watch(hero, "place floor")
	scenario("floor_max_angle_60", 3.0, "A character with a Floor Max Angle of 60 walks up a slope of 50 degrees.")
	ground()
	ramp(Vector3(1.5, 0, 0), 50)
	hero = walker(Vector3(0, 0.05, 0), {"run": Vector3(3, 0, 0)})
	hero.floor_max_angle = deg_to_rad(60)
	watch(hero, "place floor wall")
	scenario("floor_max_angle_20", 3.0, "A character with a Floor Max Angle of 20 walks at a slope of 30 degrees.")
	ground()
	ramp(Vector3(1.5, 0, 0), 30)
	hero = walker(Vector3(0, 0.05, 0), {"run": Vector3(3, 0, 0)})
	hero.floor_max_angle = deg_to_rad(20)
	watch(hero, "place floor wall")
	scenario("block_on_wall_off", 3.0, "A character with Block On Wall off walks at a slope of 60 degrees.")
	ground()
	ramp(Vector3(1.5, 0, 0), 60)
	hero = walker(Vector3(0, 0.05, 0), {"run": Vector3(3, 0, 0)})
	hero.floor_block_on_wall = false
	watch(hero, "place floor wall")
	scenario("snap_off_down", 3.0, "A character with a Floor Snap Length of 0 walks down a slope of 25 degrees, in hops.", {"place": {"within": 0.15}})
	hero = _on(25, 20, {"run": Vector3(-3, 0, 0)})
	hero.floor_snap_length = 0.0
	watch(hero, "place")
	scenario("over_a_ridge", 3.0, "A character walks up a slope of 20 degrees and over its edge down one of 20.")
	ramp(Vector3.ZERO, 20, "Ramp", 6.0)
	ramp(_up(20, 6), -20, "Down", 30.0)
	watch(walker(_up(20, 3) + Vector3(0, 0.08, 0), {"run": Vector3(3, 0, 0)}), "place floor")
	scenario("feels_a_slope", 2.0, "What a character that walks up a slope of 25 degrees reads: the floor's normal, its real velocity and last motion.")
	after(0.3)
	watch(_on(25, 5, {"run": Vector3(3, 0, 0)}, "feeler"), "place only_floor up real moved")
