## A character on the flat, at walls and steps, under ceilings, on what moves, and among bodies
extends "res://harness/cases_3d.gd"

const RIGHT := Vector3(3, 0, 0)


func _on_ground(feet: Vector3, values := {}, name := "Hero", file := "walker") -> CharacterBody3D:
	if not root.has_node("Ground"):
		ground()
	return walker(feet + Vector3(0, 0.05, 0), values, name, file)


func _wall(x: float, turned := 0.0, name := "Wall") -> StaticBody3D:
	return body(StaticBody3D.new(), name, box(Vector3(1, 6, 20)), Vector3(x, 3, 0), Vector3(0, turned, 0))


func cases() -> void:
	_flat()
	_walls()
	_steps()
	_ceilings()
	_platforms()
	_bodies()


func _flat() -> void:
	var hero: CharacterBody3D
	scenario("walks", 2.0, "A character walks on a flat floor, and stops after a second.")
	watch(_on_ground(Vector3.ZERO, {"run": Vector3(3, 0, 1), "until": 60}), "place floor wall ceiling")
	scenario("falls", 1.5, "A character falls 4 m onto a floor.")
	watch(_on_ground(Vector3(0, 4, 0)), "place floor")
	scenario("jumps", 2.0, "A character jumps in place.")
	watch(_on_ground(Vector3.ZERO, {"jump": 30}), "place floor")
	scenario("jumps_running", 2.0, "A character jumps as it runs.")
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT, "jump": 30}), "place floor")
	scenario("walks_over_seams", 2.0, "A character walks over a floor of boxes side by side.")
	for i in 8:
		body(StaticBody3D.new(), "Tile%d" % i, box(Vector3(1, 1, 4)), Vector3(i, -0.5, 0))
	watch(walker(Vector3(0, 0.05, 0), {"run": RIGHT}), "place floor")
	scenario("walks_off_a_ledge", 2.0, "A character walks off a ledge 2 m high.")
	body(StaticBody3D.new(), "Ledge", box(Vector3(4, 2, 4)), Vector3(0, 1, 0))
	watch(_on_ground(Vector3(0, 2, 0), {"run": RIGHT}), "place floor")
	scenario("steps_down_within_snap", 2.0, "A character walks off a step 8 cm high, less than its Floor Snap Length of 10 cm.")
	body(StaticBody3D.new(), "Ledge", box(Vector3(4, 0.08, 4)), Vector3(0, 0.04, 0))
	watch(_on_ground(Vector3(0, 0.08, 0), {"run": RIGHT}), "place floor")
	scenario("steps_down_snap_50", 2.0, "A character with a Floor Snap Length of 50 cm walks off a step 40 cm high.")
	body(StaticBody3D.new(), "Ledge", box(Vector3(4, 0.4, 4)), Vector3(0, 0.2, 0))
	hero = _on_ground(Vector3(0, 0.4, 0), {"run": RIGHT})
	hero.floor_snap_length = 0.5
	watch(hero, "place floor")
	for shape: Array in [["box", box(Vector3(0.8, 1.8, 0.8)), 0.9], ["ball", ball(0.5), 0.5]]:
		scenario("walks_as_a_%s" % shape[0], 2.0, "A character whose shape is a %s walks on the floor and into a wall." % shape[0])
		ground()
		_wall(4)
		hero = body(CharacterBody3D.new(), "Hero", shape[1], Vector3(0, shape[2] + 0.05, 0))
		watch(script(hero, "walker", {"run": RIGHT}), "place floor wall")
	scenario("walks_on_a_mesh", 2.0, "A character walks on a floor that is a triangle mesh.")
	var mesh := ConcavePolygonShape3D.new()
	mesh.set_faces(PackedVector3Array([Vector3(-9, 0, -9), Vector3(9, 0, -9), Vector3(9, 0, 9), Vector3(-9, 0, -9), Vector3(9, 0, 9), Vector3(-9, 0, 9)]))
	body(StaticBody3D.new(), "Mesh", mesh, Vector3.ZERO)
	watch(walker(Vector3(-1, 0.05, 0.3), {"run": RIGHT}), "place floor")
	scenario("feels_the_floor", 1.0, "What a character that walks on the flat reads of its move.")
	after(0.3)
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT}, "Hero", "feeler"), "place only_floor only_wall up out real moved met")


func _walls() -> void:
	var hero: CharacterBody3D
	scenario("walks_into_a_wall", 2.0, "A character walks straight into a wall.")
	_wall(3)
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT}), "place floor wall")
	for degrees in [10, 27, 45, 70]:
		scenario("walks_at_wall_%d" % degrees, 2.0, "A character walks into a wall it comes at %d degrees off straight (Wall Min Slide Angle is 15)." % degrees)
		_wall(3, degrees)
		watch(_on_ground(Vector3.ZERO, {"run": RIGHT}), "place floor wall")
	scenario("wall_min_slide_angle_60", 2.0, "A character with a Wall Min Slide Angle of 60 walks into a wall it comes at 27 degrees off straight.")
	_wall(3, 27)
	hero = _on_ground(Vector3.ZERO, {"run": RIGHT})
	hero.wall_min_slide_angle = deg_to_rad(60)
	watch(hero, "place floor wall")
	scenario("floats_with_min_slide_angle_60", 2.0, "A floating character with a Wall Min Slide Angle of 60 goes into a wall it comes at 27 degrees off straight.")
	_wall(3, 27)
	hero = walker(Vector3(0, 1, 0), {"run": RIGHT, "falls": false})
	hero.motion_mode = CharacterBody3D.MOTION_MODE_FLOATING
	hero.wall_min_slide_angle = deg_to_rad(60)
	watch(hero, "place wall")
	scenario("walks_into_a_corner", 2.0, "A character walks into a corner of two walls.")
	_wall(3, 40)
	_wall(3, -50, "Wall2")
	watch(_on_ground(Vector3(0, 0, 0.5), {"run": RIGHT}), "place floor wall")
	scenario("walks_along_a_wall", 2.0, "A character walks along a wall, pressed to it.")
	body(StaticBody3D.new(), "Wall", box(Vector3(20, 6, 1)), Vector3(0, 3, 1.2))
	watch(_on_ground(Vector3.ZERO, {"run": Vector3(3, 0, 1)}), "place floor wall")
	scenario("jumps_at_a_wall", 2.0, "A character that walks into a wall jumps there.")
	_wall(2)
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT, "jump": 48}), "place floor wall")
	scenario("walks_past_an_edge", 2.0, "A character walks into the edge of a box and around it.")
	body(StaticBody3D.new(), "Box", box(Vector3(1, 3, 1)), Vector3(2, 1.5, 0.8), Vector3(0, 20, 0))
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT}), "place floor")
	scenario("walks_at_a_round_post", 2.0, "A character walks into a round post, a little off its middle.")
	body(StaticBody3D.new(), "Post", ball(1.0), Vector3(3, 1, 0.5))
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT}), "place floor")
	for degrees in [0, 10, 45]:
		scenario("floats_at_wall_%d" % degrees, 2.0, "A character whose Motion Mode is Floating goes into a wall it comes at %d degrees off straight." % degrees)
		_wall(3, degrees)
		hero = walker(Vector3(0, 1, 0), {"run": RIGHT, "falls": false})
		hero.motion_mode = CharacterBody3D.MOTION_MODE_FLOATING
		watch(hero, "place floor wall")
	scenario("feels_a_wall", 2.0, "What a character that slides along a wall reads of its move.")
	after(0.3)
	_wall(2, 45)
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT}, "Hero", "feeler"), "place out only_floor only_wall real moved")
	scenario("bounces_off_walls", 3.0, "A body moved by move_and_collide bounces between two walls and a floor.", {"place": {"within": 0.25}, "number": {"ticks": 2}, "count": {"ticks": 3}})
	_wall(3)
	_wall(-3, 0, "Wall2")
	ground()
	hero = body(CharacterBody3D.new(), "Shot", ball(0.3), Vector3(0, 1.5, 0))
	watch(script(hero, "bouncer", {"speed": Vector3(6, -2, 0)}), "place hits speed")


func _steps() -> void:
	for height in [5, 10, 20, 35, 60]:
		scenario("walks_at_step_of_%d" % height, 2.0, "A character, a capsule with a radius of 40 cm, walks at a step %d cm high." % height)
		body(StaticBody3D.new(), "Step", box(Vector3(6, height * 0.01, 6)), Vector3(4.5, height * 0.005, 0))
		watch(_on_ground(Vector3.ZERO, {"run": RIGHT}), "place floor wall")
	scenario("box_at_step_of_10", 2.0, "A character whose shape is a box walks at a step 10 cm high.")
	ground()
	body(StaticBody3D.new(), "Step", box(Vector3(6, 0.1, 6)), Vector3(4.5, 0.05, 0))
	var hero := body(CharacterBody3D.new(), "Hero", box(Vector3(0.8, 1.8, 0.8)), Vector3(0, 0.95, 0)) as CharacterBody3D
	watch(script(hero, "walker", {"run": RIGHT}), "place floor wall")
	scenario("jumps_onto_a_box", 2.5, "A character jumps onto a box 80 cm high.")
	body(StaticBody3D.new(), "Box", box(Vector3(4, 0.8, 4)), Vector3(5, 0.4, 0))
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT, "jump": 30}), "place floor")
	scenario("climbs_stairs", 3.0, "A character walks up stairs whose steps are 10 cm high and 30 cm deep.")
	ground()
	for i in 12:
		body(StaticBody3D.new(), "Stair%d" % i, box(Vector3(0.3, 0.1 * (i + 1), 4)), Vector3(1.5 + 0.3 * i, 0.05 * (i + 1), 0))
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT}), "place")


func _ceilings() -> void:
	var hero: CharacterBody3D
	scenario("jumps_at_a_ceiling", 2.0, "A character jumps under a ceiling 30 cm over its head.")
	body(StaticBody3D.new(), "Ceiling", box(Vector3(10, 1, 10)), Vector3(0, 2.6, 0))
	watch(_on_ground(Vector3.ZERO, {"jump": 30}), "place floor ceiling")
	for slides in [true, false]:
		scenario("jumps_at_a_sloped_ceiling%s" % ("" if slides else "_slide_off"), 2.0, "A character that runs jumps at a ceiling sloped by 20 degrees, with Slide On Ceiling %s." % ("on" if slides else "off"))
		body(StaticBody3D.new(), "Ceiling", box(Vector3(10, 1, 10)), Vector3(3, 3.0, 0), Vector3(0, 0, -20))
		hero = _on_ground(Vector3.ZERO, {"run": RIGHT, "jump": 12})
		hero.slide_on_ceiling = slides
		watch(hero, "place floor ceiling")
	scenario("walks_under_a_low_ceiling", 2.0, "A character walks at a ceiling that comes down to lower than its head.")
	body(StaticBody3D.new(), "Ceiling", box(Vector3(8, 0.5, 6)), Vector3(4, 2.4, 0), Vector3(0, 0, -15))
	watch(_on_ground(Vector3.ZERO, {"run": RIGHT}), "place")


func _platform(values: Dictionary, at := Vector3(0, 0.5, 0), size := Vector3(4, 0.5, 4)) -> AnimatableBody3D:
	return script(body(AnimatableBody3D.new(), "Platform", box(size), at - Vector3(0, size.y * 0.5, 0)), "mover", values)


# Who lands on it a tick or two sooner is taken along for that much longer
const CARRIED := {"place": {"within": 0.12}}


func _platforms() -> void:
	var hero: CharacterBody3D
	for way: Array in [["along", Vector3(2, 0, 0)], ["up", Vector3(0, 1.5, 0)], ["down", Vector3(0, -1.0, 0)], ["down_fast", Vector3(0, -4.0, 0)], ["slanted", Vector3(1, 1, 0)]]:
		scenario("rides_%s" % way[0], 2.0, "A character stands on a platform that goes %s m/s." % str(way[1]), CARRIED)
		var high: float = 9.0 if way[1].y < 0.0 else 0.5
		_platform({"way": way[1]}, Vector3(0, high, 0))
		watch(walker(Vector3(0.5, high + 0.05, 0.5)), "place floor")
	scenario("rides_a_turning_platform", 3.0, "A character stands 1 m from the middle of a platform that turns 1 radian a second.", CARRIED)
	_platform({"turn": Vector3(0, 1, 0)})
	watch(walker(Vector3(1, 0.55, 0)), "place turn floor")
	scenario("rides_what_goes_and_turns", 2.0, "A character stands on a platform whose script sets its position and then its rotation in each tick.", CARRIED)
	_platform({"way": Vector3(2, 0, 0), "turn": Vector3(0, 1, 0)})
	watch(walker(Vector3(0.5, 0.55, 0.5)), "place floor")
	scenario("walks_on_a_platform", 2.0, "A character walks across a platform that goes along.", CARRIED)
	_platform({"way": Vector3(0, 0, 2)}, Vector3(0, 0.5, 0), Vector3(12, 0.5, 4))
	watch(walker(Vector3(-2, 0.55, 0), {"run": Vector3(2, 0, 0)}), "place floor")
	scenario("jumps_off_a_platform", 2.0, "A character jumps from a platform that goes along at 2 m/s (Platform On Leave: Add Velocity).", CARRIED)
	ground()
	_platform({"way": Vector3(0, 0, 2)})
	watch(walker(Vector3(0, 0.55, 0), {"jump": 30, "glides": true}), "place floor")
	scenario("jumps_off_a_platform_do_nothing", 2.0, "A character whose Platform On Leave is Do Nothing jumps from a platform that goes along at 2 m/s.", CARRIED)
	ground()
	_platform({"way": Vector3(0, 0, 2)})
	hero = walker(Vector3(0, 0.55, 0), {"jump": 30, "glides": true})
	hero.platform_on_leave = CharacterBody3D.PLATFORM_ON_LEAVE_DO_NOTHING
	watch(hero, "place floor")
	scenario("jumps_off_a_sinking_platform", 2.0, "A character whose Platform On Leave is Add Upward Velocity jumps from a platform that goes down at 2 m/s.", CARRIED)
	_platform({"way": Vector3(0, -2, 0)}, Vector3(0, 9, 0))
	hero = walker(Vector3(0, 9.05, 0), {"jump": 30, "glides": true})
	hero.platform_on_leave = CharacterBody3D.PLATFORM_ON_LEAVE_ADD_UPWARD_VELOCITY
	watch(hero, "place")
	scenario("platform_floor_layers_none", 2.0, "A character whose Platform Floor Layers has none stands on a platform that goes along.", CARRIED)
	_platform({"way": Vector3(1, 0, 0)})
	hero = walker(Vector3(-0.5, 0.55, 0))
	hero.platform_floor_layers = 0
	watch(hero, "place floor")
	scenario("platform_wall_layers", 2.0, "A character whose Platform Wall Layers has layer 1 is pressed in the air to a wall that goes along at 1 m/s.", CARRIED)
	script(body(AnimatableBody3D.new(), "Wall", box(Vector3(1, 8, 8)), Vector3(1, 0, 0)), "mover", {"way": Vector3(0, 0, 1)})
	hero = walker(Vector3(0, 0, 0), {"run": Vector3(2, 0, 0), "falls": false})
	hero.platform_wall_layers = 1
	watch(hero, "place wall")
	scenario("pushed_by_a_wall", 2.0, "A wall that goes along at 2 m/s comes against a character that stands.")
	script(body(AnimatableBody3D.new(), "Pusher", box(Vector3(1, 3, 4)), Vector3(-2, 1.6, 0)), "mover", {"way": Vector3(2, 0, 0)})
	watch(_on_ground(Vector3.ZERO), "place floor")
	scenario("rides_a_rising_lift_and_stops", 2.5, "A character stands on a lift that goes up for a second and stops.", CARRIED)
	_platform({"way": Vector3(0, 2, 0), "until": 60})
	watch(walker(Vector3(0, 0.55, 0)), "place floor")
	scenario("feels_a_platform", 1.5, "What a character on a platform that goes along reads of its speed.", CARRIED)
	after(0.3)
	_platform({"way": Vector3(2, 0, 0)})
	watch(walker(Vector3(0, 0.55, 0), {}, "Hero", "feeler"), "place carried real moved")
	scenario("stands_on_a_conveyor", 2.0, "A character stands on a StaticBody3D with a Constant Linear Velocity.", CARRIED)
	(ground() as StaticBody3D).constant_linear_velocity = Vector3(2, 0, 0)
	watch(walker(Vector3(0, 0.05, 0)), "place floor")
	scenario("walks_against_a_conveyor", 2.0, "A character walks along a belt that goes the other way, more slowly.", CARRIED)
	(ground() as StaticBody3D).constant_linear_velocity = Vector3(-2, 0, 0)
	watch(walker(Vector3(0, 0.05, 0), {"run": RIGHT}), "place floor")
	scenario("jumps_off_a_conveyor", 2.0, "A character jumps from a belt.", CARRIED)
	(ground() as StaticBody3D).constant_linear_velocity = Vector3(2, 0, 0)
	watch(walker(Vector3(0, 0.05, 0), {"jump": 40, "glides": true}), "place floor")
	scenario("feels_a_conveyor", 1.5, "What a character on a belt reads of its speed.", CARRIED)
	after(0.3)
	(ground() as StaticBody3D).constant_linear_velocity = Vector3(2, 0, 0)
	watch(walker(Vector3(0, 0.05, 0), {}, "Hero", "feeler"), "place carried real moved")
	scenario("stands_on_a_belt_that_starts", 2.0, "A character stands on a belt that starts after half a second, and stops after a second and a half.", CARRIED)
	script(body(AnimatableBody3D.new(), "Belt", box(Vector3(12, 0.5, 4)), Vector3(0, -0.25, 0)), "belt", {"run": Vector3(2, 0, 0), "on_at": 30, "off_at": 90})
	watch(walker(Vector3(0, 0.05, 0)), "place floor")
	scenario("stands_on_a_turning_belt", 2.0, "A character stands on a StaticBody3D with a Constant Angular Velocity.", CARRIED)
	(ground() as StaticBody3D).constant_angular_velocity = Vector3(0, 1, 0)
	watch(walker(Vector3(1, 0.05, 0)), "place floor")


func _bodies() -> void:
	var hero: CharacterBody3D
	var other: RigidBody3D
	for mass in [1, 50]:
		scenario("walks_into_a_crate_of_%d" % mass, 2.0, "A character walks into a crate of %d kg." % mass)
		other = body(RigidBody3D.new(), "Crate", box(Vector3.ONE), Vector3(2, 0.5, 0))
		other.mass = mass
		watch(_on_ground(Vector3.ZERO, {"run": RIGHT}), "place floor")
		watch(other, "place")
	scenario("stands_on_a_crate", 2.0, "A character stands on a crate of 5 kg.")
	ground()
	other = body(RigidBody3D.new(), "Crate", box(Vector3.ONE), Vector3(0, 0.5, 0))
	other.mass = 5
	watch(walker(Vector3(0, 1.05, 0)), "place floor")
	watch(other, "place")
	scenario("ball_hits_a_character", 2.0, "A ball thrown at a character that stands.", {"place": {"within": 0.4, "ticks": 4}})   # Godot's two engines are 0.4 m apart too
	watch(_on_ground(Vector3.ZERO), "place")
	other = body(RigidBody3D.new(), "Ball", ball(0.3), Vector3(-3, 1.5, 0))
	other.linear_velocity = Vector3(8, 0, 0)
	watch(other, "place")
	scenario("two_characters_meet", 2.0, "Two characters walk into each other.")
	watch(_on_ground(Vector3(-2, 0, 0), {"run": RIGHT}), "place floor")
	watch(_on_ground(Vector3(2, 0, 0), {"run": Vector3(-3, 0, 0)}, "Other"), "place floor")
	scenario("lands_on_a_character", 2.0, "A character falls onto another one's head.")
	watch(_on_ground(Vector3.ZERO), "place floor")
	watch(_on_ground(Vector3(0.05, 3, 0), {}, "Other"), "place floor")
