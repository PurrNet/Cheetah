## Godot's 2D physics nodes as the build reads them and the lowering writes them (PurrBuild2D, PurrLower
## physics2d.md): each case a scene made here of Godot's nodes, walked as the build walks the main scene and lowered
## with it, and the lines the Purr must have (or the problems it must say, each code once). Run by purr_godot_lower,
## after the import (the TileSet's texture is the PurrNet addon's icon, already in the repository).
extends SceneTree

var failed := 0
var cases := 0
var hero: Script   # a simulated CharacterBody2D's script, written at res://tests/hero2d.gd


func _initialize() -> void:
	_write("res://tests/hero2d.gd", "extends SimulatedCharacterBody2D\n\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\tvelocity.x = 100.0\n\tmove_and_slide()\n")
	hero = load("res://tests/hero2d.gd")
	_shapes()
	_bodies()
	_area_tests()
	_tiles()
	_joints()
	_characters()
	_refusals()
	_ledges()
	_speeds()
	_spawned()
	_spawned_tiles()
	_tiles_of_two_layers()
	_scaled_root()
	_mirrored()
	_spawned_character_masks()
	_merge()
	_stray_components()
	_carried_by_plain_node()
	_slots()
	_serialized_slots()
	_set_before_added(false)
	_set_before_added(true)
	print("%d of %d 2D scene cases as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


# A scene's nodes, lowered: [the lowering, its text]
func _lower(root: Node2D, scripts := []) -> PurrLower:
	var scene := []
	var build := PurrBuild.new()
	var simulated := {}
	for s in scripts:
		simulated[s.path] = true
	build._walk(root, root, simulated, scene)
	var lower := PurrLower.new()
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	return lower


func _case(name: String, lower: PurrLower, want: Array, codes := [], unwanted := []) -> void:
	cases += 1
	var got := PackedStringArray()
	for e in lower.errors:
		got.append(e.code)
	var problems := PackedStringArray()
	if codes.is_empty() and not lower.errors.is_empty():
		for e in lower.errors:
			problems.append("%s %s" % [e.code, e.message])
	if not codes.is_empty() and Array(got) != codes:
		problems.append("wanted the problems %s, and got %s: %s" % [codes, got, "; ".join(lower.errors.map(func(e): return e.message))])
	for e in lower.errors:
		if e.message.length() < 40:
			problems.append("%s's sentence says too little: %s" % [e.code, e.message])
	for w in want:
		if not w in lower.text:
			problems.append("the Purr has no `%s`" % w)
	for w in unwanted:
		if w in lower.text:
			problems.append("the Purr unexpectedly contains `%s`" % w)
	if problems.is_empty():
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s:\n    %s" % [name, "\n    ".join(problems)])
	if codes.is_empty():
		printerr("  the Purr:\n" + lower.text)


func _body(cls, at := Vector2.ZERO, turn := 0.0) -> CollisionObject2D:
	var b: CollisionObject2D = cls.new()
	b.name = "Body"
	b.position = at
	b.rotation = turn
	return b


func _shape(body: Node, shape: Shape2D, at := Vector2.ZERO, turn := 0.0, scale := Vector2.ONE) -> CollisionShape2D:
	var c := CollisionShape2D.new()
	c.name = "Shape%d" % body.get_child_count()
	c.shape = shape
	c.position = at
	c.rotation = turn
	c.scale = scale
	body.add_child(c)
	return c


func _root(children: Array) -> Node2D:
	var root := Node2D.new()
	root.name = "Main"
	for c in children:
		root.add_child(c)
	return root


func _rect(size: Vector2) -> RectangleShape2D:
	var r := RectangleShape2D.new()
	r.size = size
	return r


func _circle(radius: float) -> CircleShape2D:
	var c := CircleShape2D.new()
	c.radius = radius
	return c


# Each shape a CollisionShape2D can have, and a CollisionPolygon2D's two modes: Box2D's, in the body's frame
func _shapes() -> void:
	var floor := _body(StaticBody2D, Vector2(100, 200))
	_shape(floor, _rect(Vector2(400, 20)), Vector2(0, 10))
	_case("a RectangleShape2D: a Box, its offset the shape's place in the body", _lower(_root([floor])),
		["Box2D.Body { type = Box2D.BodyType.Static, position = float2(100.0, 200.0) }", "Box2D.Box { size = float2(400.0, 20.0), offset = float2(0.0, 10.0), friction = 1.0 }"])
	var tilted := _body(StaticBody2D)
	_shape(tilted, _rect(Vector2(20, 10)), Vector2.ZERO, PI / 4.0)
	_case("a RectangleShape2D turned in its body: a Polygon of its four corners", _lower(_root([tilted])),
		["Box2D.Polygon { points = [float2(", "friction = 1.0 }"])
	var ball := _body(RigidBody2D, Vector2(0, -50))
	ball.scale = Vector2(2, 3)
	_shape(ball, _circle(10))
	_case("a CircleShape2D on a body scaled 2 by 3: a Circle as big as the larger", _lower(_root([ball])),
		["Box2D.Circle { radius = 30.0, density = ", "sleepSpeed = 2.0"])
	var pill := _body(RigidBody2D)
	var cap := CapsuleShape2D.new()
	cap.radius = 10
	cap.height = 60
	_shape(pill, cap, Vector2(5, 0))
	_case("a CapsuleShape2D: a Capsule between its two circles' middles, along its y", _lower(_root([pill])),
		["Box2D.Capsule { a = float2(5.0, -20.0), b = float2(5.0, 20.0), radius = 10.0"])
	var hull := _body(StaticBody2D)
	var convex := ConvexPolygonShape2D.new()
	var ten := PackedVector2Array()
	for i in 10:
		ten.append(Vector2.from_angle(TAU * i / 10.0) * 50.0)
	convex.points = ten
	_shape(hull, convex)
	var lowered := _lower(_root([hull]))
	_case("a ConvexPolygonShape2D of 10 points: Box2D's polygons hold 8, so a fan of two, the second a Part", lowered,
		["Box2D.Polygon { points = [", "Spawn(Box2D.Part { of = body_0 }, Box2D.Polygon { points = ["])
	var pad := _body(StaticBody2D)
	var concave := ConcavePolygonShape2D.new()
	concave.segments = PackedVector2Array([Vector2(0, 0), Vector2(100, 0), Vector2(100, 0), Vector2(100, -50)])
	_shape(pad, concave)
	var line := SegmentShape2D.new()
	line.a = Vector2(-10, 0)
	line.b = Vector2(-60, -30)
	_shape(pad, line)
	_case("a ConcavePolygonShape2D and a SegmentShape2D: Segments, the first the body's, the rest Parts", _lower(_root([pad])),
		["Box2D.Segment { a = float2(0.0, 0.0), b = float2(100.0, 0.0), friction = 1.0 }",
			"Box2D.Part { of = body_0 }, Box2D.Segment { a = float2(100.0, 0.0), b = float2(100.0, -50.0)",
			"Box2D.Segment { a = float2(-10.0, 0.0), b = float2(-60.0, -30.0)"])
	var ell := _body(StaticBody2D)
	var solid := CollisionPolygon2D.new()
	solid.polygon = PackedVector2Array([Vector2(0, 0), Vector2(60, 0), Vector2(60, -20), Vector2(20, -20), Vector2(20, -60), Vector2(0, -60)])
	ell.add_child(solid)
	var outline := CollisionPolygon2D.new()
	outline.build_mode = CollisionPolygon2D.BUILD_SEGMENTS
	outline.polygon = PackedVector2Array([Vector2(100, 0), Vector2(140, 0), Vector2(120, -30)])
	ell.add_child(outline)
	lowered = _lower(_root([ell]))
	_case("a CollisionPolygon2D: an L in solids cut into convex Polygons; one in segments its edges, the last back to the first", lowered,
		["Box2D.Polygon { points = [", "Box2D.Segment { a = float2(100.0, 0.0), b = float2(140.0, 0.0)",
			"Box2D.Segment { a = float2(120.0, -30.0), b = float2(100.0, 0.0)"])
	cases += 1
	var pieces := lowered.text.get_slice("system Godot_Refill", 0).count("Box2D.Polygon {")
	if pieces < 2:
		failed += 1
		printerr("FAIL the L should be at least two convex polygons, and is %d" % pieces)
	else:
		print("ok   the L is %d convex polygons" % pieces)
	var nothing := _body(StaticBody2D)
	var off := _shape(nothing, _rect(Vector2(10, 10)))
	off.disabled = true
	_case("a disabled shape is left out, as Godot leaves it", _lower(_root([nothing])), [])


# A RigidBody2D's settings, and the other bodies' kinds
func _bodies() -> void:
	var r := _body(RigidBody2D, Vector2(0, -100), 0.5) as RigidBody2D
	r.mass = 4.0
	r.gravity_scale = 0.5
	r.linear_damp = 0.4
	r.angular_damp_mode = RigidBody2D.DAMP_MODE_REPLACE
	r.angular_damp = 2.0
	r.lock_rotation = true
	r.continuous_cd = RigidBody2D.CCD_MODE_CAST_SHAPE
	r.can_sleep = false
	var material := PhysicsMaterial.new()
	material.friction = 0.3
	material.bounce = 0.5
	r.physics_material_override = material
	_shape(r, _rect(Vector2(20, 10)))
	_case("a RigidBody2D: its mass over its shapes' area, damping added to the project's (combine) or its own (replace), locked turn, continuous, never asleep, its material", _lower(_root([r])),
		["Box2D.Body { type = Box2D.BodyType.Dynamic, position = float2(0.0, -100.0), angle = 0.5, gravityScale = 0.5, linearDamping = 0.5, angularDamping = 2.0, sleepSpeed = 0.0, fixedRotation = true, bullet = true }",
			"Box2D.Box { size = float2(20.0, 10.0), density = 0.02, friction = 0.3, bounce = 0.5 }", "GodotSource {"])
	var sticky := _body(RigidBody2D) as RigidBody2D
	sticky.physics_material_override = PhysicsMaterial.new()
	sticky.physics_material_override.rough = true
	sticky.physics_material_override.absorbent = true
	_shape(sticky, _circle(5))
	_shape(sticky, _circle(5), Vector2(20, 0))
	_case("a material's Rough and Absorbent: beside each of its body's shapes, a second circle's on its part", _lower(_root([sticky])),
		["Box2D.Mixing { friction = Box2D.Mix.Own, bounce = Box2D.Mix.Taken }, Box2D.Circle { radius = 5.0", "friction = 1.0 }, Box2D.Mixing { friction = Box2D.Mix.Own, bounce = Box2D.Mix.Taken });"])
	var frozen := _body(RigidBody2D) as RigidBody2D
	frozen.freeze = true
	_shape(frozen, _circle(5))
	var kinematic := _body(RigidBody2D) as RigidBody2D
	kinematic.name = "Kinematic"
	kinematic.freeze = true
	kinematic.freeze_mode = RigidBody2D.FREEZE_MODE_KINEMATIC
	_shape(kinematic, _circle(5))
	var lift := _body(AnimatableBody2D)
	lift.name = "Lift"
	_shape(lift, _rect(Vector2(40, 8)))
	_case("a frozen RigidBody2D is static (or kinematic by its freeze mode); an AnimatableBody2D kinematic", _lower(_root([frozen, kinematic, lift])),
		["Box2D.Body { type = Box2D.BodyType.Static, position = float2(0.0, 0.0) }, Box2D.Circle",
			"Box2D.Body { type = Box2D.BodyType.Kinematic, position = float2(0.0, 0.0) }, Box2D.Circle",
			"}, Box2D.Target, Godot.Frozen2D, GodotSource",   # sent where code moves it, and it says how fast
			"Box2D.Body { type = Box2D.BodyType.Kinematic, position = float2(0.0, 0.0) }, Box2D.Box",
			"}, Box2D.Target, GodotSource", "system Godot_Animate2D("])
	var floor := _body(StaticBody2D)
	floor.collision_layer = 2
	floor.collision_mask = 0
	_shape(floor, _rect(Vector2(10, 10)))
	var box := _body(RigidBody2D)
	box.name = "Box"
	box.collision_mask = 2
	_shape(box, _rect(Vector2(10, 10)))
	_case("collision layers and masks: a body's own, and each 32 bits up in the other (csharp_bake.gd asks every pair)", _lower(_root([floor, box])),
		["Box2D.CollisionFilter { category = 0x2, mask = 0x200000000 }", "Box2D.CollisionFilter { category = 0x200000001, mask = 0x100000002 }"])
	var world := _body(StaticBody2D)
	_shape(world, _rect(Vector2(10, 10)))
	_case("a 2D game's world: Box2D, told a meter is 100 pixels before each step, Godot's gravity and speeds in pixels", _lower(_root([world])),
		["[Before(Box2D.PhysicsStages.Step)]\nsystem Godot_Pixels()\n{\n    Box2D.UseLengthUnits(100.0);\n}",
			"event(EarlySpawned) FillMain(with Main, mut Box2D.Physics physics, mut GodotBuilt built)\n{\n    physics.gravity = float2(0.0, 980.0);\n    physics.touchesPerBody = true;\n    physics.dampFirst = true;\n    physics.frictionMix = Box2D.Mix.Minimum;\n    physics.bounceMix = Box2D.Mix.Added;\n    physics.keepsSpeed = true;\n    physics.contactSpeed = 300.0;\n    physics.bounceSpeed = 100.0;\n    physics.hitSpeed = 100.0;"])


# A TileMapLayer's physics layer: its tiles' collision polygons, the full squares merged into boxes
func _tiles() -> void:
	var set := TileSet.new()
	set.tile_size = Vector2i(64, 64)
	set.add_physics_layer()
	set.set_physics_layer_collision_layer(0, 1)
	var source := TileSetAtlasSource.new()
	source.texture = load("res://addons/purrnet/icons/purricon.png")
	source.texture_region_size = Vector2i(32, 32)
	set.add_source(source, 0)
	source.create_tile(Vector2i(0, 0))
	source.create_tile(Vector2i(1, 0))
	var square: TileData = source.get_tile_data(Vector2i(0, 0), 0)
	square.add_collision_polygon(0)
	square.set_collision_polygon_points(0, 0, PackedVector2Array([Vector2(-32, -32), Vector2(32, -32), Vector2(32, 32), Vector2(-32, 32)]))
	var slope: TileData = source.get_tile_data(Vector2i(1, 0), 0)
	slope.add_collision_polygon(0)
	slope.set_collision_polygon_points(0, 0, PackedVector2Array([Vector2(-32, 32), Vector2(32, -32), Vector2(32, 32)]))
	var layer := TileMapLayer.new()
	layer.name = "Ground"
	layer.tile_set = set
	layer.position = Vector2(0, 100)
	# Two rows of 4 full tiles, a column of 2 more under its left end, a slope at its right, flipped one to its left
	for x in 4:
		layer.set_cell(Vector2i(x, 0), 0, Vector2i(0, 0))
		layer.set_cell(Vector2i(x, 1), 0, Vector2i(0, 0))
	layer.set_cell(Vector2i(0, 2), 0, Vector2i(0, 0))
	layer.set_cell(Vector2i(0, 3), 0, Vector2i(0, 0))
	layer.set_cell(Vector2i(4, 1), 0, Vector2i(1, 0))
	layer.set_cell(Vector2i(-1, 1), 0, Vector2i(1, 0), TileSetAtlasSource.TRANSFORM_FLIP_H)
	var lowered := _lower(_root([layer]))
	_case("a TileMapLayer: one static body, its 10 full tiles an outline and 2 boxes a quarter of a tile inside it, its slopes polygons (one flipped)", lowered,
		["Box2D.Body { type = Box2D.BodyType.Static, position = float2(0.0, 100.0) }, Box2D.Box { size = float2(224.0, 96.0), offset = float2(128.0, 64.0), friction = 1.0 }",
			"Box2D.Part { of = body_0 }, Box2D.Box { size = float2(32.0, 128.0), offset = float2(32.0, 176.0), friction = 1.0 }",
			"Box2D.Chain { points = [float2(0.0, 0.0), float2(256.0, 0.0), float2(256.0, 128.0), float2(64.0, 128.0), float2(64.0, 256.0), float2(0.0, 256.0)], loop = true, friction = 1.0 }",
			"Box2D.Polygon { points = [float2(256.0, 128.0), float2(320.0, 64.0), float2(320.0, 128.0)], friction = 1.0 }",
			"Box2D.Polygon { points = [float2(0.0, 128.0), float2(-64.0, 64.0), float2(-64.0, 128.0)], friction = 1.0 }"])
	cases += 1
	var filled := lowered.text.get_slice("system Godot_Refill", 0)   # (a build while the game plays spawns them again)
	if filled.count("Box2D.Box {") != 2:
		failed += 1
		printerr("FAIL the TileMapLayer's 10 full tiles should be 2 boxes, and are %d" % filled.count("Box2D.Box {"))
	else:
		print("ok   10 full tiles, 2 boxes")
	var mirrored := TileMapLayer.new()
	mirrored.name = "Mirrored"
	mirrored.tile_set = set
	mirrored.scale = Vector2(1, -1)
	mirrored.set_cell(Vector2i(0, 0), 0, Vector2i(0, 0))
	_case("a mirrored TileMapLayer's outline has its solid on the same side", _lower(_root([mirrored])),
		["Box2D.Chain { points = [float2(0.0, -64.0), float2(64.0, -64.0), float2(64.0, 0.0), float2(0.0, 0.0)], loop = true, friction = 1.0 }"])
	for off: String in ["enabled", "collision_enabled"]:
		var gone := TileMapLayer.new()
		gone.name = "Gone"
		gone.tile_set = set
		gone.set_cell(Vector2i(0, 0), 0, Vector2i(0, 0))
		gone.set(off, false)
		_case("a TileMapLayer whose `%s` is off has no body" % off, _lower(_root([gone])), [], [], ["Box2D.Body", "Box2D.Chain"])


# Godot's three 2D joints, as Box2D's
func _joints() -> void:
	var anchor := _body(StaticBody2D, Vector2(0, 0))
	anchor.name = "Anchor"
	_shape(anchor, _rect(Vector2(8, 8)))
	var bob := _body(RigidBody2D, Vector2(0, 100))
	bob.name = "Bob"
	(bob as RigidBody2D).mass = 2.0
	_shape(bob, _circle(10))
	var pin := PinJoint2D.new()
	pin.name = "Pin"
	pin.node_a = NodePath("../Anchor")
	pin.node_b = NodePath("../Bob")
	pin.angular_limit_enabled = true
	pin.angular_limit_lower = -0.5
	pin.angular_limit_upper = 0.5
	var lowered := _lower(_root([anchor, bob, pin]))
	_case("a PinJoint2D: a RevoluteJoint where the pin is, its angular limit", lowered,
		["Spawn(Box2D.Joint { a = body_0, b = body_1, anchorA = float2(0.0, 0.0), angleA = 0.0, anchorB = float2(0.0, -100.0), angleB = 0.0 }, Box2D.RevoluteJoint { enableLimit = true, lowerAngle = -0.5, upperAngle = 0.5 }); // Pin"])
	anchor = _body(StaticBody2D)
	anchor.name = "Anchor"
	_shape(anchor, _rect(Vector2(8, 8)))
	var slider := _body(RigidBody2D, Vector2(0, 30))
	slider.name = "Slider"
	_shape(slider, _circle(10))
	var groove := GrooveJoint2D.new()
	groove.name = "Groove"
	groove.node_a = NodePath("../Anchor")
	groove.node_b = NodePath("../Slider")
	groove.length = 80.0
	groove.initial_offset = 30.0
	_case("a GrooveJoint2D: a WheelJoint along the joint's y, as long as its Length, B's anchor its Initial Offset along it", _lower(_root([anchor, slider, groove])),
		["anchorB = float2(0.0, 0.0), angleB = 1.5707964", "Box2D.WheelJoint { enableSpring = false, enableLimit = true, lowerTranslation = 0.0, upperTranslation = 80.0 }); // Groove"])
	anchor = _body(StaticBody2D)
	anchor.name = "Anchor"
	_shape(anchor, _rect(Vector2(8, 8)))
	var weight := _body(RigidBody2D, Vector2(0, 50))
	weight.name = "Weight"
	(weight as RigidBody2D).mass = 2.0
	_shape(weight, _circle(10))
	var spring := DampedSpringJoint2D.new()
	spring.name = "Spring"
	spring.node_a = NodePath("../Anchor")
	spring.node_b = NodePath("../Weight")
	spring.length = 50.0
	spring.rest_length = 40.0
	spring.stiffness = 32.0
	spring.damping = 4.0
	# hertz = sqrt(32 / 2) / 2 pi = 0.63662; damping ratio = 4 / (2 sqrt(32 * 2)) = 0.25
	_case("a DampedSpringJoint2D: a DistanceJoint at its Rest Length, its stiffness and damping as a spring's hertz and ratio for the body's mass", _lower(_root([anchor, weight, spring])),
		["Box2D.DistanceJoint { length = 40.0, enableSpring = true, hertz = 0.6366", "dampingRatio = 0.25 }); // Spring"])


# A simulated CharacterBody2D: Godot's settings of move_and_slide, the one shape it's cast as
func _characters() -> void:
	var c := _body(CharacterBody2D, Vector2(10, -40)) as CharacterBody2D
	c.name = "Hero"
	c.set_script(hero)
	c.floor_snap_length = 4.0
	c.collision_mask = 3
	_shape(c, _rect(Vector2(20, 40)))
	var floor := _body(StaticBody2D)
	_shape(floor, _rect(Vector2(400, 20)))
	var lowered := _lower(_root([c, floor]), [{"path": hero.resource_path, "text": hero.source_code}])
	_case("a CharacterBody2D: a kinematic body, its Godot.Character2D the scene's settings and its rectangle, move_and_slide cast against its mask", lowered,
		["Box2D.Body { type = Box2D.BodyType.Kinematic, position = float2(10.0, -40.0) }",
			"Godot.Character2D { up = float2(0.0, -1.0), floorMaxAngle = 0.7853982, snap = 4.0, margin = 0.08, slides = 4, meets = 0x3, shape = 0, size = float2(20.0, 40.0), offset = float2(0.0, 0.0) }",
			"Godot.MoveAndSlide(physics, body, character, time.dt)"])
	if (lowered.text as String).contains("loating"):
		failed += 1
		printerr("FAIL a game with no floating character has nothing of Floating motion mode")


# One-way tiles: a run along a row is one ledge, and a row under it one of its own, stood on from above too
func _ledges() -> void:
	var set := TileSet.new()
	set.tile_size = Vector2i(64, 64)
	set.add_physics_layer()
	var source := TileSetAtlasSource.new()
	source.texture = load("res://addons/purrnet/icons/purricon.png")
	source.texture_region_size = Vector2i(32, 32)
	set.add_source(source, 0)
	source.create_tile(Vector2i(0, 0))
	var data: TileData = source.get_tile_data(Vector2i(0, 0), 0)
	data.add_collision_polygon(0)
	data.set_collision_polygon_points(0, 0, PackedVector2Array([Vector2(-32, -32), Vector2(32, -32), Vector2(32, 32), Vector2(-32, 32)]))
	data.set_collision_polygon_one_way(0, 0, true)
	var layer := TileMapLayer.new()
	layer.name = "Ledges"
	layer.tile_set = set
	for x in 3:
		for y in 2:
			layer.set_cell(Vector2i(x, y), 0, Vector2i(0, 0))
	_case("one-way tiles: a box a row, each solid from above", _lower(_root([layer])),
		["Box2D.OneWay { angle = 3.1415927, arc = 3.1 }, Box2D.Box { size = float2(192.0, 64.0), offset = float2(96.0, 32.0), friction = 1.0 }",
			"Box2D.Box { size = float2(192.0, 64.0), offset = float2(96.0, 96.0), friction = 1.0 }, Box2D.OneWay { angle = 3.1415927, arc = 3.1 }"])


# A trigger, a simulated rigid body and a plain wall all have Box physics bodies. Only the trigger is an area.
func _area_tests() -> void:
	for dimension in ["2D", "3D"]:
		var flat: bool = dimension == "2D"
		var gate: Node = Area2D.new() if flat else Area3D.new()
		var skiff: Node = RigidBody2D.new() if flat else RigidBody3D.new()
		var wall: Node = StaticBody2D.new() if flat else StaticBody3D.new()
		var lift: Node = AnimatableBody2D.new() if flat else AnimatableBody3D.new()
		var frozen: Node = RigidBody2D.new() if flat else RigidBody3D.new()
		frozen.set("freeze", true)
		frozen.name = "Frozen"
		lift.name = "Lift"
		gate.name = "Gate"
		skiff.name = "Skiff"
		wall.name = "Wall"
		for node in [gate, skiff, wall, lift, frozen]:
			if flat:
				_shape(node, _circle(5))
			else:
				var shape := CollisionShape3D.new()
				shape.shape = SphereShape3D.new()
				node.add_child(shape)
		var scripts := []
		for node in [gate, skiff]:
			var path := "res://tests/%s%s.gd" % [node.name, dimension]
			var base := "SimulatedArea" if node == gate else "SimulatedRigidBody"
			var source := "class_name %s%s\nextends %s%s\n" % [node.name, dimension, base, dimension]
			_write(path, source)
			node.set_script(load(path))
			if node == skiff:
				source += """
var kind := 0

#@on(body_entered)
func _touch(body: Node@D@) -> void:
	if body is Area@D@:
		kind = 1
	elif body is AnimatableBody@D@:
		kind = 3
	elif body is StaticBody@D@:
		kind = 4
	elif body is RigidBody@D@:
		kind = 5
	elif body is PhysicsBody@D@:
		kind = 2
""".replace("@D@", dimension)
			scripts.append({"path": path, "text": source})
		var lower := _lower(_root([gate, skiff, wall, lift, frozen]), scripts)
		_case("only an Area%s gets the area tag" % dimension, lower,
			["world.Has<Godot.Area>(t.other)", "Godot.IsPhysicsBody(world, t.other)",
			"world.Has<Box%s.Body>(e) && !world.Has<Godot.Area>(e)" % dimension, ", Godot.Area, Gate%s {" % dimension, "Godot.AnimatableBody, Godot.StaticBody", "Godot.RigidBody"])
		for line in lower.text.split("\n"):
			if line.ends_with("// Lift") and ("Godot.StaticBody" not in line or "Godot.AnimatableBody" not in line):
				printerr("FAIL: an animatable body must also be a static body: ", line)
				failed += 1
			if line.ends_with("// Frozen") and ("Godot.StaticBody" in line or "Godot.RigidBody" not in line):
				printerr("FAIL: a frozen rigid body lost its node class: ", line)
				failed += 1
			if (line.ends_with("// Skiff") or line.ends_with("// Wall")) and ", Godot.Area," in line:
				printerr("FAIL: a solid body was baked as an area: ", line)
				failed += 1


# A moving body starts at the speeds its Inspector gives it, in 2D and in 3D; one at rest says nothing of them
func _speeds() -> void:
	var flat := _body(RigidBody2D) as RigidBody2D
	flat.linear_velocity = Vector2(30, -560)
	flat.angular_velocity = 2.5
	_shape(flat, _circle(5))
	_case("a RigidBody2D's Linear and Angular Velocity: what it starts at", _lower(_root([flat])),
		["velocity = float2(30.0, -560.0), spin = 2.5"])
	var deep := RigidBody3D.new()
	deep.name = "Body"
	deep.linear_velocity = Vector3(1, 2, 3)
	deep.angular_velocity = Vector3(0, 4, 0)
	var ball := CollisionShape3D.new()
	ball.shape = SphereShape3D.new()
	deep.add_child(ball)
	_case("a RigidBody3D's: the same", _lower(_root([deep])),
		["velocity = float3(1.0, 2.0, 3.0), angularVelocity = float3(0.0, 4.0, 0.0)"])


# A 2D scene code instantiates, its body of two boxes: the second is a part in Box2D's world
func _spawned() -> void:
	var slab_text := "class_name Slab2D\nextends SimulatedAnimatableBody2D\n"
	_write("res://tests/slab2d.gd", slab_text)
	var slab := AnimatableBody2D.new()
	slab.name = "Slab"
	slab.set_script(load("res://tests/slab2d.gd"))
	for i in 2:
		_shape(slab, _rect(Vector2(40, 8)), Vector2(0, i * -30)).owner = slab
	var packed := PackedScene.new()
	packed.pack(slab)
	ResourceSaver.save(packed, "res://tests/slab2d.tscn")
	slab.free()
	var text := "extends SimulatedIdentity2D\n\n@export var slab: PackedScene\n\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\tvar made := slab.instantiate() as Slab2D\n\tmade.position = position\n\tget_parent().add_child(made)\n"
	# On disk without its _step: Godot registers a class_name at import only, and this one is written since
	_write("res://tests/layer2d.gd", text.get_slice("#@simulate", 0))
	var layer := Node2D.new()
	layer.name = "Layer"
	layer.set_script(load("res://tests/layer2d.gd"))
	layer.set("slab", load("res://tests/slab2d.tscn"))
	_case("a 2D scene code instantiates, its body of two boxes: the second a Box2D.Part", _lower(_root([layer]),
		[{"path": "res://tests/layer2d.gd", "text": text}, {"path": "res://tests/slab2d.gd", "text": slab_text}]),
		["Box2D.Target", "system Godot_Animate2D(", "body.position = body.stepPosition;", "body.angle = body.stepAngle;",
			"loose entity more_0 // .\n        {\n            Box2D.Part { of = this.root };\n            Box2D.Box {"])


# A TileSet of two physics layers: the TileMapLayer is one body, as Godot has one node to touch and to leave, and the
# shapes of the second say its collision layer and mask, whatever code does with the layers of bodies
func _tiles_of_two_layers() -> void:
	var set := TileSet.new()
	set.tile_size = Vector2i(64, 64)
	var source := TileSetAtlasSource.new()
	source.texture = load("res://addons/purrnet/icons/purricon.png")
	source.texture_region_size = Vector2i(32, 32)
	set.add_source(source, 0)
	for l in 2:
		set.add_physics_layer()
		set.set_physics_layer_collision_layer(l, 1 << (2 * l))
		source.create_tile(Vector2i(l, 0))
		var data: TileData = source.get_tile_data(Vector2i(l, 0), 0)
		data.add_collision_polygon(l)
		data.set_collision_polygon_points(l, 0, PackedVector2Array([Vector2(-32, -32), Vector2(32, -32), Vector2(32, 32), Vector2(-32, 32)]))
	var text := "extends SimulatedRigidBody2D\n\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\tcollision_layer = 2\n"
	_write("res://tests/ghost2d.gd", text)
	for code_sets in [false, true]:
		var layer := TileMapLayer.new()
		layer.name = "Ground"
		layer.tile_set = set
		for x in 4:
			layer.set_cell(Vector2i(x, 0), 0, Vector2i(x / 2, 0))
		var nodes: Array[Node] = [layer]
		if code_sets:
			var ghost := _body(RigidBody2D)
			ghost.set_script(load("res://tests/ghost2d.gd"))
			ghost.name = "Ghost"
			_shape(ghost, _rect(Vector2(10, 10)))
			nodes.append(ghost)
		var lower := _lower(_root(nodes), [{"path": "res://tests/ghost2d.gd", "text": text}] if code_sets else [])
		_case("a TileMapLayer of two physics layers: one body, whose second layer's shapes have their own%s" % (", code setting others'" if code_sets else ""), lower,
			["type = Box2D.BodyType.Static, position = float2(0.0, 0.0) }, Box2D.CollisionFilter { category = 0x1, mask = 0x100000000 }%s, Box2D.Box { size = float2(96.0, 32.0), offset = float2(64.0, 32.0)" \
					% (", Godot.Layers { layer = 0x1, mask = 0x1 }" if code_sets else ""),
				"Box2D.Box { size = float2(96.0, 32.0), offset = float2(192.0, 32.0), friction = 1.0 }, Box2D.CollisionFilter { category = 0x4, mask = 0x400000000 });",
				"Box2D.Chain { points = [float2(128.0, 0.0), float2(256.0, 0.0), float2(256.0, 64.0), float2(128.0, 64.0)], loop = true, friction = 1.0 }, Box2D.CollisionFilter { category = 0x4, mask = 0x400000000 });"],
			[], ["Ground#1"])
		cases += 1
		if lower.text.get_slice("system Godot_Refill", 0).count("type = Box2D.BodyType.Static") != 1:
			failed += 1
			printerr("FAIL a TileMapLayer of two physics layers should be one body")


# A TileMapLayer in a scene: its tiles collide where the scene is an instance in the main scene, and where code
# instantiates it
func _spawned_tiles() -> void:
	var set := TileSet.new()
	set.tile_size = Vector2i(64, 64)
	set.add_physics_layer()
	set.set_physics_layer_collision_layer(0, 1)
	var source := TileSetAtlasSource.new()
	source.texture = load("res://addons/purrnet/icons/purricon.png")
	source.texture_region_size = Vector2i(32, 32)
	set.add_source(source, 0)
	source.create_tile(Vector2i(0, 0))
	var square: TileData = source.get_tile_data(Vector2i(0, 0), 0)
	square.add_collision_polygon(0)
	square.set_collision_polygon_points(0, 0, PackedVector2Array([Vector2(-32, -32), Vector2(32, -32), Vector2(32, 32), Vector2(-32, 32)]))
	var wall_text := "class_name Wall2D\nextends SimulatedIdentity2D\n"
	_write("res://tests/wall2d.gd", wall_text)
	var wall := Node2D.new()
	wall.name = "Wall"
	wall.set_script(load("res://tests/wall2d.gd"))
	var ground := TileMapLayer.new()
	ground.name = "Ground"
	ground.tile_set = set
	ground.set_cell(Vector2i(1, 0), 0, Vector2i(0, 0))
	wall.add_child(ground)
	ground.owner = wall
	var packed := PackedScene.new()
	packed.pack(wall)
	ResourceSaver.save(packed, "res://tests/wall2d.tscn")
	wall.free()
	var chain := "Box2D.Chain { points = [float2(64.0, 0.0), float2(128.0, 0.0), float2(128.0, 64.0), float2(64.0, 64.0)], loop = true, friction = 1.0 }"
	var placed: Node2D = load("res://tests/wall2d.tscn").instantiate()
	placed.position = Vector2(500, 0)
	_case("a TileMapLayer in a scene placed in the main scene", _lower(_root([placed]), [{"path": "res://tests/wall2d.gd", "text": wall_text}]),
		["Box2D.Body { type = Box2D.BodyType.Static, position = float2(500.0, 0.0) }", chain])
	var text := "extends SimulatedIdentity2D\n\n@export var wall: PackedScene\n\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\tvar made := wall.instantiate() as Wall2D\n\tmade.position = position\n\tget_parent().add_child(made)\n"
	_write("res://tests/waller2d.gd", text.get_slice("#@simulate", 0))
	var waller := Node2D.new()
	waller.name = "Waller"
	waller.set_script(load("res://tests/waller2d.gd"))
	waller.set("wall", load("res://tests/wall2d.tscn"))
	_case("a TileMapLayer in a scene code instantiates", _lower(_root([waller]),
		[{"path": "res://tests/waller2d.gd", "text": text}, {"path": "res://tests/wall2d.gd", "text": wall_text}]),
		["Box2D.Body { type = Box2D.BodyType.Static", chain])


# What is under the scaled root of a scene code instantiates is as far from it as Godot shows it
func _scaled_root() -> void:
	var texts := {"res://tests/tower3d.gd": "class_name Tower3D\nextends SimulatedIdentity\n", "res://tests/flag3d.gd": "class_name Flag3D\nextends SimulatedIdentity\n"}
	for path: String in texts:
		_write(path, texts[path])
	var tower := Node3D.new()
	tower.name = "Tower"
	tower.scale = Vector3(2, 2, 2)
	tower.position = Vector3(7, 0, 0)
	tower.set_script(load("res://tests/tower3d.gd"))
	var flag := Node3D.new()
	flag.name = "Flag"
	flag.position = Vector3(1, 3, 0)
	flag.set_script(load("res://tests/flag3d.gd"))
	tower.add_child(flag)
	flag.owner = tower
	var packed := PackedScene.new()
	packed.pack(tower)
	ResourceSaver.save(packed, "res://tests/tower3d.tscn")
	tower.free()
	var text := "extends SimulatedIdentity2D\n\n@export var tower: PackedScene\n\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\tvar made := tower.instantiate() as Tower3D\n\tget_parent().add_child(made)\n"
	_write("res://tests/builder2d.gd", text.get_slice("#@simulate", 0))
	var builder := Node2D.new()
	builder.name = "Builder"
	builder.set_script(load("res://tests/builder2d.gd"))
	builder.set("tower", load("res://tests/tower3d.tscn"))
	var scripts := [{"path": "res://tests/builder2d.gd", "text": text}]
	for path: String in texts:
		scripts.append({"path": path, "text": texts[path]})
	_case("a node under the scaled root of a scene code instantiates is as far from it as it's shown", _lower(_root([builder]), scripts),
		["localScale = float3(2.0, 2.0, 2.0) };\n        Tower3D", "        entity part_0 // Flag\n        {\n            Transform { localPosition = float3(1.0, 3.0, 0.0), "])


# A node mirrored by a negative scale has its shapes where they're shown: under a scaled node, and as a scene's root, which
# code turns by its `rotation`
func _mirrored() -> void:
	var root := Node2D.new()
	root.position = Vector2(100, 50)
	root.rotation = 0.5
	root.scale = Vector2(-2, 2)
	var holder := Node2D.new()
	holder.scale = Vector2(-1, 3)
	holder.position = Vector2(7, 0)
	root.add_child(holder)
	var at := {}
	for parent in [root, holder]:
		var body := _body(StaticBody2D, Vector2(4, 5), 0.3)
		_shape(body, _circle(5), Vector2(10, 5))
		parent.add_child(body)
		at[parent] = body
	var wall := StaticBody2D.new()
	wall.scale = Vector2(-1, 1)
	_shape(wall, _circle(5), Vector2(10, 5))
	var wrong := PackedStringArray()
	for each in [[root, at[root]], [root, at[holder]], [wall, wall]]:
		var said := PurrBuild2D.describe(each[0], each[1], {})
		var world := PurrBuild2D.world_of(each[0], each[1])
		var put := Transform2D(said.angle, said.position)
		if not (put * Transform2D(0.0, said.scale, 0.0, Vector2.ZERO)).is_equal_approx(world) and each[1] != at[holder]:   # (that one is skewed)
			wrong.append("%s is shown at %s, and is at %s" % [each[1].get_path_to(each[0]), put.scaled_local(said.scale), world])
		if not (put * (said.body.shapes[0].offset as Vector2)).is_equal_approx(world * Vector2(10, 5)):
			wrong.append("its shape is at %s, and shown at %s" % [put * (said.body.shapes[0].offset as Vector2), world * Vector2(10, 5)])
	var of_wall := PurrBuild2D.describe(wall, wall, {})
	if of_wall.angle != 0.0 or not (of_wall.body.shapes[0].offset as Vector2).is_equal_approx(Vector2(-10, 5)):
		wrong.append("a mirrored root is turned by %s, its shape at %s from it" % [of_wall.angle, of_wall.body.shapes[0].offset])
	cases += 1
	if wrong.is_empty():
		print("ok   a mirrored node's shapes are where they're shown")
	else:
		failed += 1
		printerr("FAIL a mirrored node's shapes:\n    ", "\n    ".join(wrong))
	root.free()
	wall.free()


func _spawned_character_masks() -> void:
	var mover := "class_name MaskMover2D\nextends SimulatedCharacterBody2D\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\tmove_and_slide()\n\tmove_and_collide(velocity)\n"
	var path := "res://tests/mask_mover2d.gd"
	_write(path, mover)
	var factory := "res://tests/mask_factory2d.gd"
	var fields := "extends SimulatedIdentity2D\n\n@export var first: PackedScene\n@export var second: PackedScene\n"
	_write(factory, fields)
	var spawn := fields + "\n#@simulate\nfunc _step(_delta: float) -> void:\n\tvar a := first.instantiate() as MaskMover2D\n\tget_parent().add_child(a)\n"
	for mask in [9, 1]:
		var c := _body(CharacterBody2D)
		c.set_script(load(path))
		c.collision_layer = 2
		c.collision_mask = mask
		_shape(c, _circle(8)).owner = c
		var packed := PackedScene.new()
		packed.pack(c)
		ResourceSaver.save(packed, "res://tests/mover%d.tscn" % mask)
		c.free()
		var layer := Node2D.new()
		layer.name = "Factory"
		layer.set_script(load(factory))
		layer.set("first", load("res://tests/mover9.tscn"))
		if mask == 1:
			layer.set("second", load("res://tests/mover1.tscn"))
			spawn += "\tvar b := second.instantiate() as MaskMover2D\n\tget_parent().add_child(b)\n"
		# Layer 4's platform, which only the first prefab's mask has
		var platform := _body(StaticBody2D)
		platform.collision_layer = 8
		platform.collision_mask = 0
		_shape(platform, _rect(Vector2(400, 20)))
		var lower := _lower(_root([platform, layer]), [{"path": factory, "text": spawn}, {"path": path, "text": mover}])
		var want := ["MoveAndSlide(physics, body, character, time.dt)", "MoveAndCollide(physics, body, character, character.velocity, time.dt)", "meets = 0x9, shape = 1"]
		if mask == 1:
			want.append("meets = 0x1, shape = 1")
		_case("a prefab-only character uses its own mask" if mask == 9 else "two prefabs on one script cast with different masks", lower, want)


# What the match doesn't carry of Godot's 2D physics, each said with what to do
func _refusals() -> void:
	var edge := _body(StaticBody2D)
	_shape(edge, WorldBoundaryShape2D.new())
	_shape(edge, SeparationRayShape2D.new())
	_case("a WorldBoundaryShape2D and a SeparationRayShape2D are refused (PGD0087)", _lower(_root([edge])), [], ["PGD0087", "PGD0087"])
	var ledge := _body(StaticBody2D)
	var top := _shape(ledge, _rect(Vector2(40, 8)))
	top.one_way_collision = true
	_case("a one-way shape is solid from its up, -Y here, all but straight sideways", _lower(_root([ledge])),
		["Box2D.OneWay { angle = 3.1415927, arc = 3.1 }, Box2D.Box { size = float2(40.0, 8.0), friction = 1.0 }"])
	var mixed := _body(StaticBody2D)
	_shape(mixed, _rect(Vector2(40, 8)))
	var side := _shape(mixed, _circle(5), Vector2(0, -30), PI / 2.0)
	side.one_way_collision = true
	_case("a one-way shape beside a solid one is a part of its own, its up turned as its node is", _lower(_root([mixed])),
		["Spawn(Box2D.Part { of = body_0 }, Box2D.Circle { radius = 5.0", "Box2D.OneWay { angle = -1.5707963, arc = 3.1 }"])
	var hatch := _body(StaticBody2D)
	var door := _shape(hatch, _circle(5))
	door.one_way_collision = true
	if "one_way_collision_direction" in door:   # Godot 4.7's
		door.set("one_way_collision_direction", Vector2.UP)
		_case("a one-way shape's Direction turned up: solid from below", _lower(_root([hatch])),
			["Box2D.OneWay { angle = 0.0, arc = 3.1 }"])
	var odd := _body(RigidBody2D) as RigidBody2D
	odd.center_of_mass_mode = RigidBody2D.CENTER_OF_MASS_MODE_CUSTOM
	odd.inertia = 5.0
	_shape(odd, _circle(5))
	_case("a body's own center of mass and inertia are refused (PGD0092 twice)", _lower(_root([odd])), [], ["PGD0092", "PGD0092"])
	var floating := _body(CharacterBody2D) as CharacterBody2D
	floating.set_script(hero)
	floating.motion_mode = CharacterBody2D.MOTION_MODE_FLOATING
	_shape(floating, _rect(Vector2(10, 10)))
	var floats := _lower(_root([floating]), [{"path": hero.resource_path, "text": hero.source_code}])
	_case("a floating CharacterBody2D: its motion mode, by which the package has what moves it (no other game does)", floats,
		["floating = true, wallMinSlide = 0.2617"])
	var twice := _body(CharacterBody2D)
	twice.set_script(hero)
	_shape(twice, _rect(Vector2(10, 10)))
	_shape(twice, _circle(5), Vector2(0, 10))
	_case("a CharacterBody2D of two shapes is refused (PGD0093)", _lower(_root([twice]), [{"path": hero.resource_path, "text": hero.source_code}]), [], ["PGD0093"])
	var anchor := _body(StaticBody2D)
	anchor.name = "Anchor"
	_shape(anchor, _rect(Vector2(8, 8)))
	var plain := Node2D.new()
	plain.name = "Plain"
	var pin := PinJoint2D.new()
	pin.node_a = NodePath("../Anchor")
	pin.node_b = NodePath("../Plain")
	_case("a joint to a node that isn't a body is refused (PGD0076)", _lower(_root([anchor, plain, pin])), [], ["PGD0076"])
	anchor = _body(StaticBody2D)
	anchor.name = "Anchor"
	_shape(anchor, _rect(Vector2(8, 8)))
	var weight := _body(RigidBody2D, Vector2(0, 50))
	weight.name = "Weight"
	_shape(weight, _circle(5))
	var limp := DampedSpringJoint2D.new()
	limp.node_a = NodePath("../Anchor")
	limp.node_b = NodePath("../Weight")
	limp.stiffness = 0.0
	_case("a spring with no stiffness is refused (PGD0075)", _lower(_root([anchor, weight, limp])), [], ["PGD0075"])
	var flat := _body(RigidBody2D)
	_shape(flat, _circle(5))
	var deep := RigidBody3D.new()
	deep.name = "Deep"
	var shape3 := CollisionShape3D.new()
	shape3.shape = SphereShape3D.new()
	deep.add_child(shape3)
	_case("a scene with a 2D body and a 3D one is refused (PGD0091)", _lower(_root([flat, deep])), [], ["PGD0091"])


# The cells merged as the build merges a TileMapLayer's full tiles, for the level packages/box2d/test/godot2d.purr
# has: its 14 rectangles are these
func _merge() -> void:
	var cells := {}
	for column in 125:
		var step := (column / 5) % 4
		var height := 6 if step == 1 else (10 if step == 3 else 8)
		for y in height:
			cells[Vector2i(column, -y)] = true   # up from the ground, as a TileMapLayer's rows go down
	var rects := PurrBuild2D.merge_cells(cells)
	var got := PackedStringArray()
	for r in rects:
		got.append("%d,%d,%d,%d" % [r.x, -(r.y + r.h - 1), r.w, r.h])   # the bench's: its lowest row, counted up
	got.sort()
	var want := PackedStringArray(["0,0,125,6", "0,6,5,2", "10,6,15,2", "30,6,15,2", "50,6,15,2", "70,6,15,2", "90,6,15,2",
		"110,6,15,2", "15,8,5,2", "35,8,5,2", "55,8,5,2", "75,8,5,2", "95,8,5,2", "115,8,5,2"])
	want.sort()
	cases += 1
	if got != want:
		failed += 1
		printerr("FAIL the bench's level should merge into its 14 rectangles %s, and made %d: %s" % [want, got.size(), got])
	else:
		print("ok   the bench's level of 1,000 tiles merges into its 14 rectangles")
	_outlines()


# The outlines of cells: solid on the left by the numbers, about an island one way and a hole the other, and cells that
# meet at a corner alone apart; and the solid inside them, whole
func _outlines() -> void:
	for one in [
			["a wall two wide, a cell missing behind its face", ["##", "#.", "##"], [[Vector2i(0, 0), Vector2i(2, 0), Vector2i(2, 1), Vector2i(1, 1), Vector2i(1, 2), Vector2i(2, 2), Vector2i(2, 3), Vector2i(0, 3)]]],
			["a ring", ["###", "#.#", "###"], [[Vector2i(0, 0), Vector2i(3, 0), Vector2i(3, 3), Vector2i(0, 3)], [Vector2i(1, 1), Vector2i(1, 2), Vector2i(2, 2), Vector2i(2, 1)]]],
			["two cells corner to corner", ["#.", ".#"], [[Vector2i(0, 0), Vector2i(1, 0), Vector2i(1, 1), Vector2i(0, 1)], [Vector2i(1, 1), Vector2i(2, 1), Vector2i(2, 2), Vector2i(1, 2)]]]]:
		var cells := {}
		for y in one[1].size():
			for x in one[1][y].length():
				if one[1][y][x] == "#":
					cells[Vector2i(x - 1, y - 1)] = true   # (over the origin: cells left of it and above count too)
		var got := PurrBuild2D.outline_runs(cells).map(func(run: Dictionary) -> Array: return run.points.map(func(p: Vector2i) -> Vector2i: return p + Vector2i.ONE))
		cases += 1
		if got != one[2]:
			failed += 1
			printerr("FAIL %s should be outlined %s, and is %s" % [one[0], one[2], got])
		else:
			print("ok   the outline of %s" % one[0])
		# The points of a fine grid, but on the boxes' own edges: in a box where it is a quarter of a cell inside, alone
		var boxes := PurrBuild2D.inside_cells(cells)
		var wrong := []
		for j in range(-16, 32):
			for i in range(-16, 32):
				var p := Vector2(i + 0.5, j + 0.5) / 8.0
				var solid := true
				for d in [Vector2(-1, -1), Vector2(1, -1), Vector2(-1, 1), Vector2(1, 1)]:
					solid = solid and cells.has(Vector2i((p + d * 0.25).floor()))
				if solid != boxes.any(func(b: Rect2) -> bool: return b.has_point(p)):
					wrong.append(p)
		cases += 1
		if not wrong.is_empty():
			failed += 1
			printerr("FAIL the inside of %s should be solid: %s, and at %s it differs" % [one[0], boxes, wrong])
		else:
			print("ok   the inside of %s, %d boxes" % [one[0], boxes.size()])


# A SimulatedComponent child goes on its parent's entity (a plain Node2D or Node3D's included, which it makes one); one
# under a node the match has no entity for is said, with where it goes, and the build stops (PurrBuild._stray_component)
func _stray_components() -> void:
	_write("res://tests/stun2d.gd", "extends SimulatedComponent\n\nvar hits := 1\n")
	var stun_script := load("res://tests/stun2d.gd")
	var placed := Node.new()
	placed.name = "Stun"
	placed.set_script(stun_script)
	var hero_node := _body(CharacterBody2D)
	hero_node.name = "Hero"
	hero_node.set_script(hero)
	_shape(hero_node, _circle(8))
	hero_node.add_child(placed)
	var lost := Node.new()
	lost.name = "Lost"
	lost.set_script(stun_script)
	var holder := Node.new()   # a plain Node: no place in the world, so no entity (a Node2D would be one, with the component)
	holder.name = "Holder"
	holder.add_child(lost)
	var root := _root([hero_node, holder])
	var build := PurrBuild.new()
	var scene := []
	build._walk(root, root, {"res://tests/hero2d.gd": true, "res://tests/stun2d.gd": "component"}, scene)
	root.free()
	var said := build.diagnostics.map(func(d): return d.message)
	var on_hero := scene.filter(func(n: Dictionary) -> bool: return n.get("path", "") == "Hero")
	cases += 1
	if said.size() != 1 or not said[0].contains("Holder/Lost (stun2d.gd, a SimulatedComponent) isn't right under a simulated node") \
			or on_hero.size() != 1 or on_hero[0].get("components", []).size() != 1:
		failed += 1
		printerr("FAIL a SimulatedComponent under no entity should be said once, the one under Hero kept: %s; %s" % [said, on_hero])
	else:
		print("ok   a SimulatedComponent under no entity is said with where it goes, the one under Hero is on its entity")


# A plain Node3D with a SimulatedComponent under it is an entity carrying the component
func _carried_by_plain_node() -> void:
	_write("res://tests/health3d.gd", "extends SimulatedComponent\n\nvar hp := 3\n")
	var health := Node.new()
	health.name = "Health"
	health.set_script(load("res://tests/health3d.gd"))
	health.set("hp", 5)
	var post := Node3D.new()
	post.name = "Post"
	post.position = Vector3(1, 2, 3)
	post.add_child(health)
	var root := Node3D.new()
	root.name = "Main"
	root.add_child(post)
	var scripts := [{"path": "res://tests/health3d.gd", "text": FileAccess.get_file_as_string("res://tests/health3d.gd")}]
	var scene := []
	var build := PurrBuild.new()
	build._walk(root, root, {"res://tests/health3d.gd": "component"}, scene)
	root.free()
	var lower := PurrLower.new()
	lower.lower(scripts, scene, {}, "Test")
	_case("a plain Node3D carrying a SimulatedComponent is an entity with it, where the node is", lower,
		["hp = 5", "localPosition = float3(1.0, 2.0, 3.0)"])


# Nodes dragged into slots (PurrBuild.links): a SimulatedComponent child is its parent's entity, and an array's empty
# slot is the null entity, so the slots after it keep their index
func _slots() -> void:
	_write("res://tests/keeper3d.gd", "extends SimulatedIdentity\n\n@export var guard: Node\n@export var doors: Array[Node3D]\n")
	_write("res://tests/door3d.gd", "extends SimulatedIdentity\n\nvar open := false\n")
	var paths := ["res://tests/keeper3d.gd", "res://tests/door3d.gd", "res://tests/health3d.gd"]
	var root := Node3D.new()
	root.name = "Main"
	var made := {}
	for name in ["Keeper", "Hero", "DoorA", "DoorC"]:
		var n := Node3D.new()
		n.name = name
		n.set_script(load(paths[0] if name == "Keeper" else paths[1]))
		root.add_child(n)
		made[name] = n
	var health := Node.new()
	health.name = "Health"
	health.set_script(load(paths[2]))
	made.Hero.add_child(health)
	made.Keeper.set("guard", health)
	made.Keeper.set("doors", [made.DoorA, null, made.DoorC] as Array[Node3D])
	var scripts := paths.map(func(p): return {"path": p, "text": FileAccess.get_file_as_string(p)})
	var simulated := {paths[0]: true, paths[1]: true, paths[2]: "component"}
	var scene := []
	var build := PurrBuild.new()
	build._walk(root, root, simulated, scene)
	root.free()
	var lower := PurrLower.new()
	lower.lower(scripts, scene, {}, "Test")
	var text := lower.text
	var hero := _entity_var(text, "Hero")
	var door_a := _entity_var(text, "DoorA")
	var door_c := _entity_var(text, "DoorC")
	_case("a slot holding a SimulatedComponent child holds its parent's entity, and an empty slot of an array the null entity",
		lower, ["guard = %s" % hero, "doors = [%s, default, %s]" % [door_a, door_c]])


# Only a nonempty serialized path that Godot failed to turn into a simulated node reference is a problem.
func _serialized_slots() -> void:
	var script := "res://tests/canal2d.gd"
	var source := """class_name Canal2D\nextends SimulatedIdentity2D

@export var barge: Node2D
@export var spare: Node2D
@export var empty: Node2D
@export var _local: Node2D
"""
	_write(script, source)
	var target := "res://tests/barge2d.gd"
	var other := "extends SimulatedIdentity2D\n"
	_write(target, other)
	var scripts := [{"path": script, "text": source}, {"path": target, "text": other}]
	for valid in [false, true]:
		var path := "res://tests/slots_valid.tscn" if valid else "res://tests/slots_missing.tscn"
		_write(path, """[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://tests/canal2d.gd" id="1"]
[ext_resource type="Script" path="res://tests/barge2d.gd" id="2"]

[node name="Main" type="Node2D"]

[node name="Canal" type="Node2D" parent="."%s]
script = ExtResource("1")
barge = NodePath("../Barge")
empty = NodePath("")
_local = NodePath("../Barge")

[node name="Barge" type="Node2D" parent="."]
script = ExtResource("2")
""" % (' node_paths=PackedStringArray("barge")' if valid else ""))
		var build := PurrBuild.new()
		var scene: Array = build._scene_nodes(path, {script: true, target: true})
		var lower := PurrLower.new()
		lower.main_scene = path
		lower.lower(scripts, scene, {}, "Test")
		if valid:
			_case("a saved reference with node_paths links normally alongside empty and local fields", lower,
				["barge = " + _entity_var(lower.text, "Barge")])
		else:
			_case("a saved path loaded as null needs node_paths", lower, [], ["PGD0106"])
			for e in lower.errors:
				if e.file != path or "Canal2D.barge" not in e.message or "../Barge" not in e.message or "node_paths" not in e.message:
					printerr("FAIL: missing scene, slot, saved path or repair in ", e)
					failed += 1
		# The C# bake reads the same scene using the identity manifest to select serialized entity fields.
		var fields := []
		for slot in ["barge", "spare", "empty", "_local"]:
			fields.append({"name": slot, "serialized": true, "kind": "local" if slot == "_local" else "state", "shape": 0})
		var by_path := {script: {"name": "Canal2D", "fields": fields}, target: {"name": "Barge2D"}}
		var packed := load(path) as PackedScene
		var root := packed.instantiate()
		var cs := PurrBuildCSharp.new()
		var nodes := []
		cs._read_scene(root, by_path, {}, [{"form": "entity"}], nodes, [], [])
		cs._check_unresolved_links(packed, nodes)
		root.free()
		if cs.diagnostics.size() != lower.errors.size() or (not cs.diagnostics.is_empty() and
				(cs.diagnostics[0].code != "PGD0106" or cs.diagnostics[0].message != lower.errors[0].message)):
			printerr("FAIL: C# and GDScript must agree on unresolved slots: ", cs.diagnostics, lower.errors)
			failed += 1


# A scene code instantiates, a slot of which the Inspector set and the code sets again before adding it: the code's
# node is kept, and the Inspector's only fills a slot the code left empty (as a C# game's)
func _set_before_added(component: bool) -> void:
	var mark_text := "extends SimulatedIdentity2D\n"
	_write("res://tests/mark2d.gd", mark_text)
	var shot_text := "class_name Shot2D\nextends SimulatedIdentity2D\n\n@export var target: Node\n@export var marks: Array[Node]\n"
	_write("res://tests/shot2d.gd", shot_text)
	var shot := Node2D.new()
	shot.name = "Shot"
	shot.set_script(load("res://tests/shot2d.gd"))
	var aim := Node.new() if component else Node2D.new()
	aim.name = "Aim"
	var aim_path := "res://tests/aim.gd" if component else "res://tests/mark2d.gd"
	if component:
		_write(aim_path, "extends SimulatedComponent\n\nvar hits := 1\n")
	aim.set_script(load(aim_path))
	shot.add_child(aim)
	aim.owner = shot
	shot.set("target", aim)
	shot.set("marks", [aim] as Array[Node])
	var packed := PackedScene.new()
	packed.pack(shot)
	var scene_path := "res://tests/component_shot.tscn" if component else "res://tests/shot2d.tscn"
	ResourceSaver.save(packed, scene_path)
	shot.free()
	var text := "extends SimulatedIdentity2D\n\n@export var shot: PackedScene\n@export var enemy: Node2D\n\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\tvar made := shot.instantiate() as Shot2D\n\tmade.target = enemy\n\tget_parent().add_child(made)\n"
	_write("res://tests/maker2d.gd", text.get_slice("#@simulate", 0))
	var maker := Node2D.new()
	maker.name = "Maker"
	maker.set_script(load("res://tests/maker2d.gd"))
	maker.set("shot", load(scene_path))
	var enemy := Node2D.new()
	enemy.name = "Enemy"
	enemy.set_script(load("res://tests/mark2d.gd"))
	maker.set("enemy", enemy)
	var scripts := [{"path": "res://tests/maker2d.gd", "text": text},
		{"path": "res://tests/shot2d.gd", "text": shot_text}, {"path": "res://tests/mark2d.gd", "text": mark_text}]
	if component:
		scripts.append({"path": aim_path, "text": FileAccess.get_file_as_string(aim_path)})
	var lower := _lower(_root([maker, enemy]), scripts)
	if component:
		_case("a link to a component on the spawned root is said in its prefab", lower,
			["target = this.root, marks = [this.root] };", "GodotLinks.Give1(value, given) at made;", "PurrEmbed_Hidden_GodotScene"])
		return
	_case("a slot code set before adding a scene it instantiates keeps the code's node; the Inspector's fills only an empty one",
		lower, ["made__given |= 1;", "if ((given & 1) == 0 && linked.target == default) linked.target = was.target;", "if (linked.marks.count == 0) linked.marks = was.marks;",
			"PurrEmbed_Destroyed_GodotPart", "PurrEmbed_Shown_GodotPart", "PurrEmbed_Hidden_GodotPart"])


# The variable the lowering spawns a node's entity in, by the node's path ("?" where there is none)
func _entity_var(text: String, path: String) -> String:
	var found := RegEx.create_from_string("(?m)var (\\w+) = Spawn\\([^\\n]*// %s$" % path).search(text)
	return found.get_string(1) if found else "?"


func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()
