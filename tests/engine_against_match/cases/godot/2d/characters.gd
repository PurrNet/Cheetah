## A character on the flat, at walls and steps, under ceilings, on what moves, and among bodies
extends "res://harness/cases_2d.gd"

const RIGHT := {"run": 200.0}


func _on_ground(x: float, values := {}, name := "Hero", file := "walker", height := 0.0) -> CharacterBody2D:
	if not root.has_node("Ground"):
		ground()
	return walker(Vector2(x, -3 - height), values, name, file)


func _block(name: String, size: Vector2, at: Vector2, turned := 0.0) -> StaticBody2D:
	return body(StaticBody2D.new(), name, box(size), at, turned)


func cases() -> void:
	_flat()
	_walls()
	_steps()
	_platforms()
	_one_way()
	_bodies()


func _flat() -> void:
	var hero: CharacterBody2D
	scenario("walks", 2.0, "A character walks on a flat floor, and stops after a second.")
	watch(_on_ground(0, {"run": 200.0, "until": 60}), "place floor wall ceiling")
	scenario("falls", 1.5, "A character falls 400 px onto a floor.")
	watch(_on_ground(0, {}, "Hero", "walker", 400), "place floor")
	scenario("jumps", 2.0, "A character jumps in place.")
	watch(_on_ground(0, {"jump": 30}), "place floor")
	scenario("jumps_running", 2.0, "A character jumps as it runs.")
	watch(_on_ground(0, {"run": 200.0, "jump": 30}), "place floor")
	scenario("walks_over_seams", 2.0, "A character walks over a floor of boxes side by side.")
	for i in 10:
		_block("Tile%d" % i, Vector2(64, 64), Vector2(i * 64, 32))
	watch(walker(Vector2(0, -3), RIGHT), "place floor")
	scenario("walks_over_tiles", 2.0, "A character walks over the tiles of a TileMapLayer, and into one that stands on them.")
	var tiles := add(TileMapLayer.new(), "Tiles") as TileMapLayer
	tiles.tile_set = _tile_set()
	for x in 12:
		tiles.set_cell(Vector2i(x - 1, 0), 0, Vector2i.ZERO)
	tiles.set_cell(Vector2i(5, -1), 0, Vector2i.ZERO)
	watch(walker(Vector2(0, -3), RIGHT), "place floor wall")
	scenario("walks_off_a_ledge", 2.0, "A character walks off a ledge 200 px high.", {"place": {"within": 5.0}})
	_block("Ledge", Vector2(300, 200), Vector2(0, -100))
	watch(_on_ground(0, RIGHT, "Hero", "walker", 200), "place floor")
	scenario("steps_down_snap_40", 2.0, "A character with a Floor Snap Length of 40 px walks off a step 30 px high.")
	_block("Ledge", Vector2(300, 30), Vector2(0, -15))
	hero = _on_ground(0, RIGHT, "Hero", "walker", 30)
	hero.floor_snap_length = 40.0
	watch(hero, "place floor")
	for shape: Array in [["box", box(Vector2(28, 60)), 30.0], ["ball", ball(25), 25.0]]:
		scenario("walks_as_a_%s" % shape[0], 2.0, "A character whose shape is a %s walks on the floor and into a wall." % shape[0])
		ground()
		_block("Wall", Vector2(50, 400), Vector2(300, -200))
		hero = body(CharacterBody2D.new(), "Hero", shape[1], Vector2(0, -3 - shape[2]))
		watch(script(hero, "walker", RIGHT), "place floor wall")
	scenario("feels_the_floor", 1.0, "What a character that walks on the flat reads of its move.")
	after(0.3)
	watch(_on_ground(0, RIGHT, "Hero", "feeler"), "place only_floor only_wall up out real moved met")


func _tile_set() -> TileSet:
	var made_ := TileSet.new()
	made_.tile_size = Vector2i(64, 64)
	made_.add_physics_layer()
	var source := TileSetAtlasSource.new()
	var picture := PlaceholderTexture2D.new()
	picture.size = Vector2(64, 64)
	source.texture = picture
	source.texture_region_size = Vector2i(64, 64)
	made_.add_source(source, 0)
	source.create_tile(Vector2i.ZERO)
	var data := source.get_tile_data(Vector2i.ZERO, 0)
	data.add_collision_polygon(0)
	data.set_collision_polygon_points(0, 0, PackedVector2Array([Vector2(-32, -32), Vector2(32, -32), Vector2(32, 32), Vector2(-32, 32)]))
	return made_


func _walls() -> void:
	var hero: CharacterBody2D
	scenario("walks_into_a_wall", 2.0, "A character walks straight into a wall.")
	_block("Wall", Vector2(50, 400), Vector2(200, -200))
	watch(_on_ground(0, RIGHT), "place floor wall")
	scenario("jumps_at_a_wall", 2.0, "A character that walks into a wall jumps there.")
	_block("Wall", Vector2(50, 600), Vector2(200, -300))
	watch(_on_ground(0, {"run": 200.0, "jump": 60}), "place floor wall")
	scenario("walks_at_a_round_post", 2.0, "A character walks into a round post whose middle is 20 px over the floor.")
	body(StaticBody2D.new(), "Post", ball(60), Vector2(250, -20))
	watch(_on_ground(0, RIGHT), "place floor")
	scenario("feels_a_wall", 2.0, "What a character that walks into a wall reads of its move.")
	after(1.2)
	_block("Wall", Vector2(50, 400), Vector2(200, -200))
	watch(_on_ground(0, RIGHT, "Hero", "feeler"), "place out only_floor only_wall")
	for degrees in [0, 10, 27, 45, 70]:
		scenario("floats_at_wall_%d" % degrees, 2.0, "A character whose Motion Mode is Floating goes into a wall it comes at %d degrees off straight." % degrees)
		_block("Wall", Vector2(50, 1000), Vector2(200, 0), degrees)
		hero = body(CharacterBody2D.new(), "Hero", ball(20), Vector2.ZERO)
		hero.motion_mode = CharacterBody2D.MOTION_MODE_FLOATING
		watch(script(hero, "floater", {"run": Vector2(200, 0)}), "place floor wall")
	scenario("floats_with_min_slide_angle_60", 2.0, "A floating character with a Wall Min Slide Angle of 60 goes into a wall it comes at 27 degrees off straight.")
	_block("Wall", Vector2(50, 1000), Vector2(200, 0), 27)
	hero = body(CharacterBody2D.new(), "Hero", ball(20), Vector2.ZERO)
	hero.motion_mode = CharacterBody2D.MOTION_MODE_FLOATING
	hero.wall_min_slide_angle = deg_to_rad(60)
	watch(script(hero, "floater", {"run": Vector2(200, 0)}), "place floor wall")
	scenario("floats_into_a_corner", 2.0, "A floating character goes into a corner of two walls.")
	_block("Wall", Vector2(50, 1000), Vector2(200, 0))
	_block("Wall2", Vector2(1000, 50), Vector2(0, 150))
	hero = body(CharacterBody2D.new(), "Hero", ball(20), Vector2.ZERO)
	hero.motion_mode = CharacterBody2D.MOTION_MODE_FLOATING
	watch(script(hero, "floater", {"run": Vector2(200, 100)}), "place floor wall")
	scenario("bounces_off_walls", 3.0, "A body moved by move_and_collide bounces between two walls and a floor.", {"place": {"within": 15.0}, "number": {"ticks": 2}, "count": {"ticks": 3}})
	_block("Wall", Vector2(50, 1000), Vector2(200, 0))
	_block("Wall2", Vector2(50, 1000), Vector2(-200, 0))
	_block("Floor", Vector2(1000, 50), Vector2(0, 100))
	watch(script(body(CharacterBody2D.new(), "Shot", ball(10), Vector2.ZERO), "bouncer", {"speed": Vector2(400, 130)}), "place hits speed")


func _steps() -> void:
	for height in [2, 5, 12, 25, 50]:
		scenario("walks_at_step_of_%d" % height, 2.0, "A character, a capsule with a radius of 14 px, walks at a step %d px high." % height)
		_block("Step", Vector2(1000, height), Vector2(600, -height * 0.5))
		watch(_on_ground(0, RIGHT), "place floor wall")
	scenario("jumps_onto_a_box", 2.5, "A character jumps onto a box 60 px high.")
	_block("Box", Vector2(400, 60), Vector2(350, -30))
	watch(_on_ground(0, {"run": 200.0, "jump": 20}), "place floor")
	scenario("jumps_at_a_ceiling", 2.0, "A character jumps under a ceiling 30 px over its head.")
	_block("Ceiling", Vector2(400, 50), Vector2(0, -115))
	watch(_on_ground(0, {"jump": 30}), "place floor ceiling")
	for slides in [true, false]:
		scenario("jumps_at_a_sloped_ceiling%s" % ("" if slides else "_slide_off"), 2.0, "A character that runs jumps at a ceiling sloped by 20 degrees, with Slide On Ceiling %s." % ("on" if slides else "off"))
		_block("Ceiling", Vector2(1000, 50), Vector2(200, -150), 20)
		var hero := _on_ground(0, {"run": 100.0, "jump": 12})
		hero.slide_on_ceiling = slides
		watch(hero, "place floor ceiling")


# Who lands on it a tick or two sooner is taken along for that much longer
const CARRIED := {"place": {"within": 10.0}}


func _platform(values: Dictionary, at := Vector2(0, -50)) -> AnimatableBody2D:
	return script(body(AnimatableBody2D.new(), "Platform", box(Vector2(300, 30)), at + Vector2(0, 15)), "mover", values)


func _platforms() -> void:
	var hero: CharacterBody2D
	for way: Array in [["along", Vector2(150, 0)], ["up", Vector2(0, -100)], ["down", Vector2(0, 80)], ["down_fast", Vector2(0, 300)], ["slanted", Vector2(80, -80)]]:
		scenario("rides_%s" % way[0], 2.0, "A character stands on a platform that goes %s px/s." % str(way[1]), CARRIED)
		_platform({"way": way[1]})
		watch(walker(Vector2(30, -53)), "place floor")
	scenario("rides_a_turning_platform", 3.0, "A character stands 80 px from the middle of a platform that turns 0.2 radians a second.", CARRIED)
	_platform({"turn": 0.2})
	watch(walker(Vector2(80, -53)), "place floor")
	scenario("walks_on_a_platform", 2.0, "A character walks on a platform that goes the other way.", CARRIED)
	_platform({"way": Vector2(-60, 0)})
	watch(walker(Vector2(-60, -53), {"run": 100.0}), "place floor")
	for leave: Array in [["", CharacterBody2D.PLATFORM_ON_LEAVE_ADD_VELOCITY, "Add Velocity"], ["_do_nothing", CharacterBody2D.PLATFORM_ON_LEAVE_DO_NOTHING, "Do Nothing"]]:
		scenario("jumps_off_a_platform%s" % leave[0], 2.0, "A character whose Platform On Leave is %s jumps from a platform that goes along at 150 px/s." % leave[2], CARRIED)
		ground()
		_platform({"way": Vector2(150, 0)})
		hero = walker(Vector2(0, -53), {"jump": 30, "glides": true})
		hero.platform_on_leave = leave[1]
		watch(hero, "place floor")
	scenario("platform_floor_layers_none", 2.0, "A character whose Platform Floor Layers has none stands on a platform that goes along.", CARRIED)
	_platform({"way": Vector2(60, 0)})
	hero = walker(Vector2(-30, -53))
	hero.platform_floor_layers = 0
	watch(hero, "place floor")
	scenario("pushed_by_a_wall", 2.0, "A wall that goes along at 150 px/s comes against a character that stands.")
	script(body(AnimatableBody2D.new(), "Pusher", box(Vector2(50, 200)), Vector2(-150, -105)), "mover", {"way": Vector2(150, 0)})
	watch(_on_ground(0), "place floor")
	scenario("feels_a_platform", 1.5, "What a character on a platform that goes along reads of its speed.", CARRIED)
	after(0.3)
	_platform({"way": Vector2(100, 0)})
	watch(walker(Vector2(0, -53), {}, "Hero", "feeler"), "place carried real moved")
	scenario("stands_on_a_conveyor", 2.0, "A character stands on a StaticBody2D with a Constant Linear Velocity.", CARRIED)
	(ground() as StaticBody2D).constant_linear_velocity = Vector2(100, 0)
	watch(walker(Vector2(0, -3)), "place floor")
	scenario("walks_against_a_conveyor", 2.0, "A character walks along a belt that goes the other way, more slowly.", CARRIED)
	(ground() as StaticBody2D).constant_linear_velocity = Vector2(-100, 0)
	watch(walker(Vector2(0, -3), RIGHT), "place floor")
	scenario("jumps_off_a_conveyor", 2.0, "A character jumps from a belt.", CARRIED)
	(ground() as StaticBody2D).constant_linear_velocity = Vector2(100, 0)
	watch(walker(Vector2(0, -3), {"jump": 40, "glides": true}), "place floor")
	scenario("feels_a_conveyor", 1.5, "What a character on a belt reads of its speed.", CARRIED)
	after(0.3)
	(ground() as StaticBody2D).constant_linear_velocity = Vector2(100, 0)
	watch(walker(Vector2(0, -3), {}, "Hero", "feeler"), "place carried real moved")
	scenario("stands_on_a_belt_that_starts", 2.0, "A character stands on a belt that starts after half a second, and stops after a second and a half.", CARRIED)
	script(body(AnimatableBody2D.new(), "Belt", box(Vector2(1200, 30)), Vector2(0, 15)), "belt", {"run": Vector2(200, 0), "on_at": 30, "off_at": 90})
	watch(walker(Vector2(0, -3)), "place floor")
	scenario("stands_on_a_turning_belt", 2.0, "A character stands on a StaticBody2D with a Constant Angular Velocity.", CARRIED)
	(ground() as StaticBody2D).constant_angular_velocity = 0.5
	watch(walker(Vector2(0, -3)), "place floor")


func _through(at: Vector2) -> StaticBody2D:
	var made_ := _block("Through", Vector2(300, 16), at)
	(made_.get_child(0) as CollisionShape2D).one_way_collision = true
	return made_


func _one_way() -> void:
	scenario("one_way_lands", 1.5, "A character falls onto a one-way platform.")
	_through(Vector2(0, -100))
	watch(_on_ground(0, {}, "Hero", "walker", 250), "place floor")
	scenario("one_way_jumps_through", 2.5, "A character jumps up through a one-way platform and lands on it.")
	_through(Vector2(0, -80))
	watch(_on_ground(0, {"jump": 30}), "place floor")
	scenario("one_way_walks_past", 2.0, "A character walks through a one-way platform that is as high as it.")
	_through(Vector2(350, -30))
	watch(_on_ground(0, RIGHT), "place floor wall")
	scenario("one_way_ball", 2.0, "A ball thrown up through a one-way platform lands on it.", {"place": {"within": 12.0, "ticks": 3}})
	_through(Vector2(0, -100))
	var thrown := body(RigidBody2D.new(), "Ball", ball(15), Vector2(0, -15)) as RigidBody2D
	ground()
	thrown.linear_velocity = Vector2(0, -600)
	watch(thrown, "place")


func _bodies() -> void:
	var other: RigidBody2D
	for mass in [1, 50]:
		scenario("walks_into_a_crate_of_%d" % mass, 2.0, "A character walks into a crate of %d kg." % mass)
		other = body(RigidBody2D.new(), "Crate", box(Vector2(60, 60)), Vector2(150, -30))
		other.mass = mass
		watch(_on_ground(0, RIGHT), "place floor")
		watch(other, "place")
	scenario("stands_on_a_crate", 2.0, "A character stands on a crate of 5 kg.")
	ground()
	other = body(RigidBody2D.new(), "Crate", box(Vector2(60, 60)), Vector2(0, -30))
	other.mass = 5
	watch(walker(Vector2(0, -63)), "place floor")
	watch(other, "place")
	scenario("two_characters_meet", 2.0, "Two characters walk into each other.")
	watch(_on_ground(-150, RIGHT), "place floor")
	watch(_on_ground(150, {"run": -200.0}, "Other"), "place floor")
	scenario("lands_on_a_character", 2.0, "A character falls onto another one's head.")
	watch(_on_ground(0), "place floor")
	watch(_on_ground(3, {}, "Other", "walker", 200), "place floor")
