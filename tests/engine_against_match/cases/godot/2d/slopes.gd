## A character on slopes, from the side
extends "res://harness/cases_2d.gd"


# A point of the ramp of `_on()`, `along` pixels up it
static func _up(degrees: float, along: float) -> Vector2:
	return Vector2(cos(deg_to_rad(degrees)), -sin(deg_to_rad(degrees))) * along


# A character that starts on a ramp, `along` pixels up it, a little off it
func _on(degrees: float, along: float, values := {}, file := "walker") -> CharacterBody2D:
	ramp(Vector2.ZERO, degrees)
	return walker(_up(degrees, along) - Vector2(0, 3 + 14 / cos(deg_to_rad(degrees)) - 14), values, "Hero", file)


func cases() -> void:
	for degrees in [10, 20, 30, 40, 50, 60, 70, 80]:
		scenario("walks_at_slope_of_%d" % degrees, 3.0, "A character walks at 200 px/s from the floor into a slope of %d degrees (Floor Max Angle is 45)." % degrees)
		ground()
		ramp(Vector2(100, 0), degrees)
		# (Godot's own says is_on_wall() for a single tick as it comes to one it can walk up)
		watch(walker(Vector2(0, -3), {"run": 200.0}), "place floor wall" if degrees > 45 else "place floor")
	for degrees in [10, 20, 30, 40]:
		scenario("stands_on_slope_of_%d" % degrees, 3.0, "A character stands still on a slope of %d degrees." % degrees)
		watch(_on(degrees, 700), "place floor")
	for degrees in [10, 25, 40]:
		for snap in [1, 10]:
			scenario("walks_down_slope_of_%d_snap_%d" % [degrees, snap], 3.0, "A character walks at 200 px/s down a slope of %d degrees, its Floor Snap Length %d px." % [degrees, snap], {"place": {"within": 5.0 if degrees < 40 else 14.0}})
			var down := _on(degrees, 1500, {"run": -200.0})
			down.floor_snap_length = snap
			watch(down, "place floor")
	for degrees in [55, 70]:
		scenario("starts_on_slope_of_%d" % degrees, 1.1, "A character with no keys pressed starts on a slope of %d degrees, too steep to stand on, and slides down 400 px of it." % degrees, {"place": {"within": 6.0}})
		ground()
		watch(_on(degrees, 600), "place floor wall")
	scenario("stops_on_slope", 3.0, "A character walks up a slope of 25 degrees for a second and stops there.")
	watch(_on(25, 300, {"run": 200.0, "until": 60}), "place floor")
	scenario("jumps_on_slope", 3.0, "A character that walks up a slope of 20 degrees jumps after a second.")
	watch(_on(20, 300, {"run": 200.0, "jump": 60}), "place floor")
	scenario("stands_pulled", 3.0, "A character with gravity added on the floor too stands on a slope of 30 degrees (Stop On Slope is on).")
	watch(_on(30, 700, {"pulled": true}), "place floor")
	scenario("slides_with_stop_on_slope_off", 3.0, "A character with gravity added on the floor too, and Stop On Slope off, on a slope of 30 degrees.", {"place": {"within": 12.0}})
	var hero := _on(30, 700, {"pulled": true})
	hero.floor_stop_on_slope = false
	watch(hero, "place floor")
	for up in [true, false]:
		scenario("constant_speed_%s" % ("up" if up else "down"), 3.0, "A character with Constant Speed walks %s a slope of 35 degrees." % ("up" if up else "down"))
		hero = _on(35, 1000, {"run": 200.0 if up else -200.0})
		hero.floor_constant_speed = true
		watch(hero, "place floor")
	scenario("floor_max_angle_60", 3.0, "A character with a Floor Max Angle of 60 walks up a slope of 50 degrees.")
	ground()
	ramp(Vector2(100, 0), 50)
	hero = walker(Vector2(0, -3), {"run": 200.0})
	hero.floor_max_angle = deg_to_rad(60)
	watch(hero, "place floor wall")
	scenario("floor_max_angle_20", 3.0, "A character with a Floor Max Angle of 20 walks at a slope of 30 degrees.")
	ground()
	ramp(Vector2(100, 0), 30)
	hero = walker(Vector2(0, -3), {"run": 200.0})
	hero.floor_max_angle = deg_to_rad(20)
	watch(hero, "place floor wall")
	scenario("over_a_ridge", 3.0, "A character walks up a slope of 20 degrees and over its edge down one of 20.")
	ramp(Vector2.ZERO, 20, "Ramp", 400.0)
	ramp(_up(20, 400), -20, "Down", 2000.0)
	watch(walker(_up(20, 200) - Vector2(0, 5), {"run": 200.0}), "place floor")
	scenario("feels_a_slope", 2.0, "What a character that walks up a slope of 25 degrees reads: the floor's normal, its real velocity and last motion.")
	after(0.3)
	watch(_on(25, 300, {"run": 200.0}, "feeler"), "place only_floor up real moved")
