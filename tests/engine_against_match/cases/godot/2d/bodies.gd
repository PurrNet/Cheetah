## Rigid bodies: how they fall, bounce, slide, turn and are pushed
extends "res://harness/cases_2d.gd"

const BOX := Vector2(50, 50)


func _rigid(name: String, shape: Shape2D, at: Vector2, values := {}, turned := 0.0) -> RigidBody2D:
	var made_ := body(RigidBody2D.new(), name, shape, at, turned) as RigidBody2D
	for field: String in values:
		made_.set(field, values[field])
	return made_


func _of(friction: float, bounce := 0.0, rough := false, absorbent := false) -> PhysicsMaterial:
	var made_ := PhysicsMaterial.new()
	made_.friction = friction
	made_.bounce = bounce
	made_.rough = rough
	made_.absorbent = absorbent
	return made_


func cases() -> void:
	_falls()
	_slides()
	_pairs()
	_pushes()
	_settings()
	_together()


func _falls() -> void:
	for shape: Array in [["ball", ball(25)], ["box", box(BOX)], ["capsule", capsule(20, 80)]]:
		scenario("%s_falls" % shape[0], 2.0, "A %s of 1 kg falls 300 px onto a floor." % shape[0], SOFT)
		ground()
		watch(_rigid("Body", shape[1], Vector2(0, -350)), "place turn")
	scenario("box_falls_tilted", 3.0, "A box turned by 30 degrees falls onto a floor, and comes to lie flat.", {"place": {"within": 15.0, "ticks": 6}, "turn": {"within": 15.0, "ticks": 6}})
	ground()
	watch(_rigid("Body", box(BOX), Vector2(0, -100), {}, 30), "place turn")
	scenario("polygon_falls", 2.0, "A convex polygon falls onto a floor.", SOFT)
	var hull := ConvexPolygonShape2D.new()
	hull.points = PackedVector2Array([Vector2(-50, 0), Vector2(50, 0), Vector2(0, -50)])
	ground()
	watch(_rigid("Body", hull, Vector2(0, -100)), "place turn")
	scenario("dumbbell_falls", 2.0, "A body of two balls and a box between them falls onto a floor.", SOFT)
	ground()
	var bell := _rigid("Body", box(Vector2(100, 10)), Vector2(0, -200))
	hold(bell, ball(20), Vector2(-50, 0))
	hold(bell, ball(20), Vector2(50, 0))
	watch(bell, "place turn")
	for bounce in [3, 6, 9]:
		scenario("bounces_%d" % bounce, 3.0, "A ball with a Bounce of 0.%d falls 200 px onto a floor with none." % bounce, {"place": {"within": 12.0, "ticks": 3}})
		ground()
		watch(_rigid("Ball", ball(25), Vector2(0, -225), {"physics_material_override": _of(1, bounce * 0.1)}), "place")
	scenario("both_bounce", 3.0, "A ball with a Bounce of 0.4 falls onto a floor with a Bounce of 0.4.", {"place": {"within": 12.0, "ticks": 3}})
	ground().physics_material_override = _of(1, 0.4)
	watch(_rigid("Ball", ball(25), Vector2(0, -225), {"physics_material_override": _of(1, 0.4)}), "place")
	scenario("absorbent_floor", 3.0, "A ball with a Bounce of 0.8 falls onto a floor whose material is Absorbent, with a Bounce of 0.5.", {"place": {"within": 12.0, "ticks": 3}})
	ground().physics_material_override = _of(1, 0.5, false, true)
	watch(_rigid("Ball", ball(25), Vector2(0, -225), {"physics_material_override": _of(1, 0.8)}), "place")
	for thrown: Array in [["thrown_at_rough_floor", 50.0, Vector2(1600, 300), 0.0, "bounces twice, slowed and turned by each"],
			["thrown_fast_at_rough_floor", 11.0, Vector2(2800, 1200), 0.0, "bounces, and turns the way the floor drags it"],
			["thrown_with_backspin", 50.0, Vector2(300, 400), -20.0, "with a backspin of 20 radians a second bounces back"]]:
		scenario(thrown[0], 1.2, "A ball thrown at a floor they rub on %s." % thrown[4], {"place": {"within": 30.0, "ticks": 2}, "number": {"within": 3.0, "ticks": 2}})
		ground().physics_material_override = _of(0.4)
		watch(script(_rigid("Ball", ball(thrown[1]), Vector2(0, -150), {"linear_velocity": thrown[2], "angular_velocity": thrown[3],
			"physics_material_override": _of(0.4, 0.6)}), "crate"), "place onward" if thrown[0] == "thrown_fast_at_rough_floor" else "place turning")


func _slides() -> void:
	var slid := {"place": {"within": 15.0}, "turn": {"within": 4.0, "ticks": 4}}
	for pair: Array in [["1_1", 1.0, 1.0], ["5_1", 0.5, 1.0], ["5_5", 0.5, 0.5], ["2_8", 0.2, 0.8], ["0_1", 0.0, 1.0]]:
		scenario("slides_%s" % pair[0], 2.0, "A box thrown along the floor at 500 px/s, its Friction %s and the floor's %s." % [pair[1], pair[2]], slid)
		ground().physics_material_override = _of(pair[2])
		watch(_rigid("Box", box(Vector2(100, 40)), Vector2(0, -20), {"linear_velocity": Vector2(500, 0), "physics_material_override": _of(pair[1])}), "place turn")
	scenario("slides_rough", 2.0, "A box thrown along the floor at 500 px/s, its Friction 0.2 and the floor's 0.8 with Rough on.", slid)
	ground().physics_material_override = _of(0.8, 0.0, true)
	watch(_rigid("Box", box(Vector2(100, 40)), Vector2(0, -20), {"linear_velocity": Vector2(500, 0), "physics_material_override": _of(0.2)}), "place")
	for friction in [2, 6]:
		scenario("box_on_slope_%d" % friction, 2.0, "A box on a slope of 20 degrees, both with a Friction of 0.%d." % friction, slid)
		ramp(Vector2.ZERO, 20).physics_material_override = _of(friction * 0.1)
		var up := Vector2(cos(deg_to_rad(20)), -sin(deg_to_rad(20)))
		watch(_rigid("Box", box(Vector2(100, 40)), up * 1000 + Vector2(up.y, -up.x) * 20, {"physics_material_override": _of(friction * 0.1)}, -20), "place turn")
	scenario("ball_rolls_along", 3.0, "A ball thrown along the floor at 300 px/s begins to roll.", {"place": {"within": 15.0}, "turn": {"within": 10.0, "ticks": 2}})
	ground()
	watch(_rigid("Ball", ball(25), Vector2(0, -25), {"linear_velocity": Vector2(300, 0)}), "place turn")
	for mode: Array in [["combine", RigidBody2D.DAMP_MODE_COMBINE], ["replace", RigidBody2D.DAMP_MODE_REPLACE]]:
		for damp in [0, 2]:
			scenario("damped_%d_%s" % [damp, mode[0]], 2.0, "A body goes and turns with no gravity, its Linear and Angular Damp %d, Damp Mode %s." % [damp, (mode[0] as String).capitalize()], {"place": {"within": 10.0}, "turn": {"within": 4.0}})
			watch(_rigid("Body", box(BOX), Vector2.ZERO, {"gravity_scale": 0.0, "linear_velocity": Vector2(400, 100), "angular_velocity": 2.0,
				"linear_damp": damp, "angular_damp": damp, "linear_damp_mode": mode[1], "angular_damp_mode": mode[1]}), "place turn")


# Every pair of a body's settings and its floor's: no PhysicsMaterial, one, and one that's Rough (or Absorbent)
func _pairs() -> void:
	for its: String in ["none", "plain", "rough"]:
		for floors: String in ["none", "plain", "rough"]:
			scenario("slides_%s_on_%s" % [its, floors], 2.0, "A box thrown along the floor at 500 px/s: its material %s (Friction 0.6) and the floor's %s (0.3)." % [its, floors], {"place": {"within": 15.0}, "turn": {"within": 4.0, "ticks": 4}})
			var under := ground()
			if floors != "none":
				under.physics_material_override = _of(0.3, 0.0, floors == "rough")
			var box_ := _rigid("Box", box(Vector2(100, 40)), Vector2(0, -20), {"linear_velocity": Vector2(500, 0)})
			if its != "none":
				box_.physics_material_override = _of(0.6, 0.0, its == "rough")
			watch(box_, "place turn")
	for its: String in ["none", "plain", "absorbent"]:
		for floors: String in ["none", "plain", "absorbent"]:
			scenario("bounces_%s_on_%s" % [its, floors], 3.0, "A ball falls 200 px onto a floor: its material %s (Bounce 0.7) and the floor's %s (0.2)." % [its, floors], {"place": {"within": 12.0, "ticks": 3}})
			var under := ground()
			if floors != "none":
				under.physics_material_override = _of(1, 0.2, false, floors == "absorbent")
			var ball_ := _rigid("Ball", ball(25), Vector2(0, -225))
			if its != "none":
				ball_.physics_material_override = _of(1, 0.7, false, its == "absorbent")
			watch(ball_, "place")


# How a script pushes a body: by what, where from its middle, and how much for those that turn it
const PUSHES := {
	"central_impulse": [Vector2(300, -200), Vector2.ZERO, 0.0], "impulse": [Vector2(0, 100), Vector2(20, 0), 0.0], "torque_impulse": [Vector2.ZERO, Vector2.ZERO, 1500.0],
	"central_force": [Vector2(600, 0), Vector2.ZERO, 0.0], "force": [Vector2(0, 100), Vector2(20, 0), 0.0], "torque": [Vector2.ZERO, Vector2.ZERO, 3000.0],
	"velocity": [Vector2(200, 100), Vector2.ZERO, 0.0], "place": [Vector2(300, 200), Vector2.ZERO, 0.0]}


func _pushes() -> void:
	for how: String in PUSHES:
		for other in [false, true]:
			scenario("%s_on_%s" % [how, "another" if other else "itself"], 1.5, "A script gives %s body of 2 kg a %s after half a second." % ["another" if other else "its own", how.replace("_", " ")])
			var one := _rigid("Body", box(BOX), Vector2.ZERO, {"gravity_scale": 0.0, "mass": 2.0})
			var values := {"how": how, "push": PUSHES[how][0], "where": PUSHES[how][1], "spin": PUSHES[how][2], "at": 30}
			script(one, "crate", {} if other else values)
			if other:
				values.target = one
				script(add(Node2D.new(), "Pusher"), "pusher", values)
			watch(one, "place turn")
	scenario("made_lopsided_and_pushed", 1.5, "A script makes a scene whose body has its shape off its middle, and that pushes itself at a point two ticks later.")
	watch(script(add(Node2D.new(), "Rafter"), "rafter"), "at turned")
	for how: Array in [["as_made", "nothing else"], ["shape_off", "one is disabled for a while"], ["shape_moved", "one is elsewhere for a while"], ["larger", "one is a larger one for a while"],
			["woken", "it's off for a while"], ["hinged", "it's on a pin"]]:
		scenario("lopsided_%s" % how[0], 1.2, "A body of two boxes, whose weight isn't about its middle, goes and turns: %s." % how[1])
		var lopsided := _rigid("Body", box(BOX), Vector2.ZERO, {"gravity_scale": 0.0, "mass": 2.0}, 30.0)
		hold(lopsided, box(BOX), Vector2(100, 0))
		hold(lopsided, box(Vector2(150, 50)), Vector2(-50, 0)).disabled = true
		# (What is off goes off a tick later in the match: so slowly that a tick of it is little)
		var slowly := 0.3 if how[0] == "woken" else 1.0
		script(lopsided, "lopsided", {"push": Vector2(50, 100) * slowly, "turn": 3.0 * slowly, "how": ["as_made", "shape_off", "shape_moved", "larger"].find(how[0])})
		watch(lopsided, "place turn goes turns")
		if how[0] == "woken":
			script(add(Node2D.new(), "Waker"), "waker", {"body": lopsided})
		if how[0] == "hinged":
			var post := body(StaticBody2D.new(), "Post", box(Vector2(10, 10)), Vector2(0, -400))
			var pin := add(PinJoint2D.new(), "Pin") as PinJoint2D
			pin.node_a = pin.get_path_to(post)
			pin.node_b = pin.get_path_to(lopsided)
	scenario("spin_on_itself", 1.5, "A script sets its body's angular velocity after half a second.")
	watch(script(_rigid("Body", box(BOX), Vector2.ZERO, {"gravity_scale": 0.0}), "crate", {"how": "spin", "spin": 3.0, "at": 30}), "place turn")
	scenario("turn_on_itself", 1.5, "A script sets its body's rotation after half a second.")
	watch(script(_rigid("Body", box(BOX), Vector2.ZERO, {"gravity_scale": 0.0}), "crate", {"how": "turn", "spin": 1.0, "at": 30}), "place turn")


func _settings() -> void:
	for scale: Array in [["0", 0.0], ["half", 0.5], ["up", -1.0]]:
		scenario("gravity_scale_%s" % scale[0], 1.0, "A body with a Gravity Scale of %s." % scale[1])
		watch(_rigid("Body", ball(25), Vector2.ZERO, {"gravity_scale": scale[1]}), "place")
	scenario("lock_rotation", 2.0, "A tilted box with Lock Rotation falls onto a floor.", SOFT)
	ground()
	watch(_rigid("Body", box(BOX), Vector2(0, -200), {"lock_rotation": true}, 30), "place turn")
	for mode: Array in [["static", RigidBody2D.FREEZE_MODE_STATIC], ["kinematic", RigidBody2D.FREEZE_MODE_KINEMATIC]]:
		scenario("frozen_%s" % mode[0], 1.5, "A frozen body (Freeze Mode %s) hangs in the air, and a ball falls on it." % (mode[0] as String).capitalize(), SOFT)
		watch(_rigid("Body", box(Vector2(100, 100)), Vector2.ZERO, {"freeze": true, "freeze_mode": mode[1]}), "place turn")
		watch(_rigid("Ball", ball(15), Vector2(0, -200)), "place")
	scenario("starts_asleep", 1.5, "A body that starts asleep in the air (Sleeping on).")
	watch(_rigid("Body", ball(25), Vector2.ZERO, {"sleeping": true}), "place")
	scenario("thrown", 1.5, "A body thrown with a turn.", {"place": {"within": 10.0}})
	watch(_rigid("Body", box(BOX), Vector2.ZERO, {"linear_velocity": Vector2(400, -600), "angular_velocity": 3.0}), "place turn")
	scenario("center_of_mass", 1.5, "A body with a custom Center of Mass gets an impulse at its middle.")
	watch(script(_rigid("Body", box(BOX), Vector2.ZERO, {"gravity_scale": 0.0, "center_of_mass_mode": RigidBody2D.CENTER_OF_MASS_MODE_CUSTOM, "center_of_mass": Vector2(20, 0)}), "crate", {"how": "impulse", "push": Vector2(0, 100), "at": 12}), "place turn")
	scenario("custom_inertia", 1.5, "A body with an Inertia of its own gets a torque impulse.")
	watch(script(_rigid("Body", box(BOX), Vector2.ZERO, {"gravity_scale": 0.0, "inertia": 2000.0}), "crate", {"how": "torque_impulse", "spin": 3000.0, "at": 12}), "place turn")
	scenario("constant_force", 1.5, "A body with a Constant Force and a Constant Torque.")
	watch(_rigid("Body", box(BOX), Vector2.ZERO, {"gravity_scale": 0.0, "constant_force": Vector2(200, 0), "constant_torque": 300.0}), "place turn")
	for mode: Array in [["", RigidBody2D.CCD_MODE_DISABLED], ["_ccd", RigidBody2D.CCD_MODE_CAST_SHAPE]]:
		scenario("fast_at_a_thin_wall%s" % mode[0], 0.7, "A ball at 6000 px/s comes at a wall 10 px thick, with Continuous CD %s." % ("on" if mode[0] else "off"), {"place": {"within": 50.0, "ticks": 2}})
		body(StaticBody2D.new(), "Wall", box(Vector2(10, 600)), Vector2(520, 0))
		watch(_rigid("Ball", ball(10), Vector2.ZERO, {"linear_velocity": Vector2(6000, 0), "gravity_scale": 0.0, "continuous_cd": mode[1]}), "place")


func _together() -> void:
	for masses: Array in [["1_1", 1.0, 1.0], ["1_5", 1.0, 5.0], ["5_1", 5.0, 1.0]]:
		scenario("hits_another_%s" % masses[0], 1.5, "A ball of %s kg hits one of %s kg that rests, with no gravity." % [masses[1], masses[2]], {"place": {"within": 10.0, "ticks": 2}})
		watch(_rigid("Ball", ball(25), Vector2.ZERO, {"gravity_scale": 0.0, "mass": masses[1], "linear_velocity": Vector2(400, 0)}), "place")
		watch(_rigid("Other", ball(25), Vector2(200, 0), {"gravity_scale": 0.0, "mass": masses[2]}), "place")
	scenario("stack_stands", 3.0, "A stack of four boxes stands.")
	ground()
	for i in 4:
		watch(_rigid("Box%d" % i, box(BOX), Vector2(0, -25 - 50 * i)), "place turn")
	scenario("pushed_by_a_door", 2.0, "A door that goes along pushes a crate over the floor.", {"place": {"within": 8.0, "ticks": 2}})
	ground()
	# (Godot now and then flings the crate away with a door down to its foot, by what else there is)
	script(body(AnimatableBody2D.new(), "Door", box(Vector2(30, 60)), Vector2(-100, -40)), "mover", {"way": Vector2(100, 0)})
	watch(_rigid("Crate", box(BOX), Vector2(0, -25)), "place turn")
	scenario("rides_a_platform", 2.0, "A crate lies on a platform that goes along at 60 px/s.", {"place": {"within": 10.0, "ticks": 2}})
	script(body(AnimatableBody2D.new(), "Platform", box(Vector2(300, 30)), Vector2(0, 15)), "mover", {"way": Vector2(60, 0)})
	watch(_rigid("Crate", box(BOX), Vector2(0, -25)), "place turn")
	scenario("on_a_conveyor", 2.0, "A crate lies on a StaticBody2D with a Constant Linear Velocity.", {"place": {"within": 10.0, "ticks": 2}})
	ground().constant_linear_velocity = Vector2(100, 0)
	watch(_rigid("Crate", box(BOX), Vector2(0, -25)), "place")
	scenario("slides_onto_a_conveyor", 2.5, "A crate slides from a floor onto a belt that goes back.", {"place": {"within": 10.0, "ticks": 2}})
	ground()
	body(StaticBody2D.new(), "Belt", box(Vector2(2000, 30)), Vector2(1100, 14)).constant_linear_velocity = Vector2(-200, 0)
	watch(_rigid("Crate", box(BOX), Vector2(40, -26), {"linear_velocity": Vector2(500, 0), "physics_material_override": _of(0.3, 0)}), "place")
	scenario("on_a_slanted_conveyor", 2.0, "A crate on a ramp of 15 degrees whose belt goes up it.", {"place": {"within": 10.0, "ticks": 2}})
	ramp(Vector2(-1000, 0), 15.0).constant_linear_velocity = Vector2(150, 0).rotated(deg_to_rad(-15.0))
	watch(_rigid("Crate", box(BOX), Vector2(-500, -tan(deg_to_rad(15.0)) * 500.0 - 25.0 / cos(deg_to_rad(15.0)) - 1.0), {}, -15.0), "place")
	scenario("falls_on_a_belt_that_goes_up", 0.9, "A crate falls on a StaticBody2D whose Constant Linear Velocity is up.", {"place": {"within": 10.0, "ticks": 2}})
	ground().constant_linear_velocity = Vector2(0, -400)
	watch(_rigid("Crate", box(BOX), Vector2(0, -75)), "place")
	scenario("on_a_belt_that_starts", 4.0, "A crate that has come to rest lies on a belt that starts after 1.7 s, and stops after 3.", {"place": {"within": 10.0, "ticks": 2}})
	script(body(AnimatableBody2D.new(), "Belt", box(Vector2(1200, 30)), Vector2(0, 15)), "belt", {"run": Vector2(100, 0), "on_at": 100, "off_at": 180})
	watch(_rigid("Crate", box(BOX), Vector2(0, -25)), "place")
	scenario("on_a_belt_that_starts_awake", 3.0, "...and one whose Can Sleep is off.", {"place": {"within": 10.0, "ticks": 2}})
	script(body(AnimatableBody2D.new(), "Belt", box(Vector2(1200, 30)), Vector2(0, 15)), "belt", {"run": Vector2(100, 0), "on_at": 100, "off_at": 150})
	watch(_rigid("Crate", box(BOX), Vector2(0, -25), {"can_sleep": false}), "place")
	scenario("on_a_belt_that_moves", 2.0, "A crate on a belt that goes along itself, the other way.", {"place": {"within": 10.0, "ticks": 2}})
	script(body(AnimatableBody2D.new(), "Belt", box(Vector2(1200, 30)), Vector2(0, 15)), "belt", {"run": Vector2(100, 0), "way": Vector2(-50, 0)})
	watch(_rigid("Crate", box(BOX), Vector2(0, -25)), "place")
	scenario("on_a_turning_belt", 2.0, "A crate on a StaticBody2D with a Constant Angular Velocity.", {"place": {"within": 10.0, "ticks": 2}, "turn": {"within": 6.0, "ticks": 2}})
	ground().constant_angular_velocity = 0.5
	watch(_rigid("Crate", box(BOX), Vector2(0, -25)), "place turn")
	scenario("counts_touches", 1.4, "A ball that bounces counts what it touches by body_entered (Contact Monitor on).", {"count": {"ticks": 4}})
	ground()
	watch(script(_rigid("Ball", ball(25), Vector2(0, -200), {"contact_monitor": true, "max_contacts_reported": 4, "physics_material_override": _of(1, 0.6)}), "crate"), "touched")
	scenario("lands_on_segments", 2.0, "A ball falls onto the outline of a hill, a CollisionPolygon2D in Segments mode, and rolls down.", {"place": {"within": 25.0, "ticks": 4}})
	var hill := add(StaticBody2D.new(), "Hill")
	var outline := add(CollisionPolygon2D.new(), "Outline", hill) as CollisionPolygon2D
	outline.build_mode = CollisionPolygon2D.BUILD_SEGMENTS
	outline.polygon = PackedVector2Array([Vector2(-300, 100), Vector2(-100, 0), Vector2(300, 100)])
	watch(_rigid("Ball", ball(20), Vector2(-60, -120)), "place")
