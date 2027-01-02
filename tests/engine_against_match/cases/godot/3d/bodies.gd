## Rigid bodies: how they fall, bounce, slide, turn and are pushed
extends "res://harness/cases_3d.gd"


func _rigid(name: String, shape: Shape3D, at: Vector3, values := {}, turned := Vector3.ZERO) -> RigidBody3D:
	var made := body(RigidBody3D.new(), name, shape, at, turned) as RigidBody3D
	for field: String in values:
		made.set(field, values[field])
	return made


func _of(friction: float, bounce := 0.0, rough := false, absorbent := false) -> PhysicsMaterial:
	var made := PhysicsMaterial.new()
	made.friction = friction
	made.bounce = bounce
	made.rough = rough
	made.absorbent = absorbent
	return made


func cases() -> void:
	_falls()
	_bounces()
	_slides()
	_pairs()
	_damps()
	_pushes()
	_settings()
	_together()


func _falls() -> void:
	for shape: Array in [["ball", ball(0.5)], ["box", box(Vector3.ONE)], ["capsule", capsule(0.4, 1.8)]]:
		scenario("%s_falls" % shape[0], 2.0, "A %s of 1 kg falls 3 m onto a floor." % shape[0], SOFT)
		ground()
		watch(_rigid("Body", shape[1], Vector3(0, 3, 0)), "place turn")
	scenario("box_falls_tilted", 3.0, "A box turned by 30 degrees falls 1 m onto a floor, and comes to lie flat.", {"place": {"within": 0.25, "ticks": 6}, "turn": {"within": 15.0, "ticks": 6}})
	ground()
	watch(_rigid("Body", box(Vector3.ONE), Vector3(0, 1.7, 0), {}, Vector3(0, 0, 30)), "place turn")
	scenario("hull_falls", 2.0, "A convex hull falls onto a floor.", SOFT)
	var hull := ConvexPolygonShape3D.new()
	hull.points = PackedVector3Array([Vector3(-1, 0, -1), Vector3(1, 0, -1), Vector3(1, 0, 1), Vector3(-1, 0, 1), Vector3(0, 1, 0)])
	ground()
	watch(_rigid("Body", hull, Vector3(0, 1, 0)), "place turn")
	scenario("cylinder_falls", 2.0, "A cylinder falls onto a floor.", SOFT)
	var cylinder := CylinderShape3D.new()
	ground()
	watch(_rigid("Body", cylinder, Vector3(0, 2.5, 0)), "place turn")
	scenario("dumbbell_falls", 2.0, "A body of two balls and a box between them falls onto a floor.", SOFT)
	ground()
	var bell := _rigid("Body", box(Vector3(2, 0.2, 0.2)), Vector3(0, 2, 0))
	hold(bell, ball(0.4), Vector3(-1, 0, 0))
	hold(bell, ball(0.4), Vector3(1, 0, 0))
	watch(bell, "place turn")


func _bounces() -> void:
	for bounce in [3, 6, 9]:
		scenario("bounces_%d" % bounce, 3.0, "A ball with a Bounce of 0.%d falls 2 m onto a floor with none." % bounce, {"place": {"within": 0.12, "ticks": 3}})
		ground()
		watch(_rigid("Ball", ball(0.5), Vector3(0, 2.5, 0), {"physics_material_override": _of(1, bounce * 0.1)}), "place")
	scenario("floor_bounces", 3.0, "A ball with no material falls onto a floor with a Bounce of 0.8.", {"place": {"within": 0.12, "ticks": 3}})
	ground().physics_material_override = _of(1, 0.8)
	watch(_rigid("Ball", ball(0.5), Vector3(0, 2.5, 0)), "place")
	scenario("both_bounce", 3.0, "A ball with a Bounce of 0.4 falls onto a floor with a Bounce of 0.4.", {"place": {"within": 0.12, "ticks": 3}})
	ground().physics_material_override = _of(1, 0.4)
	watch(_rigid("Ball", ball(0.5), Vector3(0, 2.5, 0), {"physics_material_override": _of(1, 0.4)}), "place")
	scenario("absorbent_floor", 3.0, "A ball with a Bounce of 0.8 falls onto a floor whose material is Absorbent, with a Bounce of 0.5.", {"place": {"within": 0.12, "ticks": 3}})
	ground().physics_material_override = _of(1, 0.5, false, true)
	watch(_rigid("Ball", ball(0.5), Vector3(0, 2.5, 0), {"physics_material_override": _of(1, 0.8)}), "place")
	for thrown: Array in [["thrown_at_rough_floor", 0.5, Vector3(16, -3, 0), 0.0, "bounces twice, slowed and turned by each"],
			["thrown_fast_at_rough_floor", 0.11, Vector3(28, -12, 0), 0.0, "bounces, and turns the way the floor drags it"],
			["thrown_with_backspin", 0.5, Vector3(3, -4, 0), 20.0, "with a backspin of 20 radians a second bounces back"]]:
		scenario(thrown[0], 1.2, "A ball thrown at a floor they rub on %s." % thrown[4], {"place": {"within": 0.3, "ticks": 2}, "number": {"within": 3.0, "ticks": 2}})
		ground().physics_material_override = _of(0.4)
		watch(script(_rigid("Ball", ball(thrown[1]), Vector3(0, 1.5, 0), {"linear_velocity": thrown[2], "angular_velocity": Vector3(0, 0, thrown[3]),
			"physics_material_override": _of(0.4, 0.6)}), "crate"), "place onward" if thrown[0] == "thrown_fast_at_rough_floor" else "place turning")


func _slides() -> void:
	for pair: Array in [["1_1", 1.0, 1.0], ["5_1", 0.5, 1.0], ["1_5", 1.0, 0.5], ["5_5", 0.5, 0.5], ["2_8", 0.2, 0.8], ["0_1", 0.0, 1.0]]:
		scenario("slides_%s" % pair[0], 2.0, "A box thrown along the floor at 5 m/s, its Friction %s and the floor's %s." % [pair[1], pair[2]], {"place": {"within": 0.15}, "turn": {"within": 4.0, "ticks": 4}})
		ground().physics_material_override = _of(pair[2])
		watch(_rigid("Box", box(Vector3(1, 0.5, 1)), Vector3(0, 0.25, 0), {"linear_velocity": Vector3(5, 0, 0), "physics_material_override": _of(pair[1])}), "place turn")
	scenario("slides_rough", 2.0, "A box thrown along the floor at 5 m/s, its Friction 0.2 and the floor's 0.8 with Rough on.", {"place": {"within": 0.15}})
	ground().physics_material_override = _of(0.8, 0.0, true)
	watch(_rigid("Box", box(Vector3(1, 0.5, 1)), Vector3(0, 0.25, 0), {"linear_velocity": Vector3(5, 0, 0), "physics_material_override": _of(0.2)}), "place")
	for friction in [2, 6]:
		scenario("box_on_slope_%d" % friction, 2.0, "A box on a slope of 20 degrees, both with a Friction of 0.%d." % friction, {"place": {"within": 0.15}})
		ramp(Vector3.ZERO, 20).physics_material_override = _of(friction * 0.1)
		var up := Vector3(cos(deg_to_rad(20)), sin(deg_to_rad(20)), 0)
		watch(_rigid("Box", box(Vector3(1, 0.5, 1)), up * 15 + Vector3(-up.y, up.x, 0) * 0.25, {"physics_material_override": _of(friction * 0.1)}, Vector3(0, 0, 20)), "place turn")
	scenario("ball_rolls_down", 2.0, "A ball rolls down a slope of 20 degrees.", {"place": {"within": 0.15}, "turn": {"within": 10.0, "ticks": 2}})
	ramp(Vector3.ZERO, 20)
	watch(_rigid("Ball", ball(0.5), Vector3(cos(deg_to_rad(20)), sin(deg_to_rad(20)), 0) * 15 + Vector3(-sin(deg_to_rad(20)), cos(deg_to_rad(20)), 0) * 0.5), "place turn")
	scenario("ball_rolls_along", 3.0, "A ball thrown along the floor at 4 m/s begins to roll.", {"place": {"within": 0.15}, "turn": {"within": 10.0, "ticks": 2}})
	ground()
	watch(_rigid("Ball", ball(0.5), Vector3(0, 0.5, 0), {"linear_velocity": Vector3(4, 0, 0)}), "place turn")


# Every pair of a body's settings and its floor's: no PhysicsMaterial, one, and one that's Rough (or Absorbent)
func _pairs() -> void:
	for its: String in ["none", "plain", "rough"]:
		for floors: String in ["none", "plain", "rough"]:
			scenario("slides_%s_on_%s" % [its, floors], 2.0, "A box thrown along the floor at 5 m/s: its material %s (Friction 0.6) and the floor's %s (0.3)." % [its, floors], {"place": {"within": 0.15}, "turn": {"within": 4.0, "ticks": 4}})
			var under := ground()
			if floors != "none":
				under.physics_material_override = _of(0.3, 0.0, floors == "rough")
			var box_ := _rigid("Box", box(Vector3(1, 0.5, 1)), Vector3(0, 0.25, 0), {"linear_velocity": Vector3(5, 0, 0)})
			if its != "none":
				box_.physics_material_override = _of(0.6, 0.0, its == "rough")
			watch(box_, "place turn")
	for its: String in ["none", "plain", "absorbent"]:
		for floors: String in ["none", "plain", "absorbent"]:
			scenario("bounces_%s_on_%s" % [its, floors], 3.0, "A ball falls 2 m onto a floor: its material %s (Bounce 0.7) and the floor's %s (0.2)." % [its, floors], {"place": {"within": 0.12, "ticks": 3}})
			var under := ground()
			if floors != "none":
				under.physics_material_override = _of(1, 0.2, false, floors == "absorbent")
			var ball_ := _rigid("Ball", ball(0.5), Vector3(0, 2.5, 0))
			if its != "none":
				ball_.physics_material_override = _of(1, 0.7, false, its == "absorbent")
			watch(ball_, "place")


func _damps() -> void:
	for mode: Array in [["combine", RigidBody3D.DAMP_MODE_COMBINE], ["replace", RigidBody3D.DAMP_MODE_REPLACE]]:
		for damp in [0, 2]:
			scenario("damped_%d_%s" % [damp, mode[0]], 2.0, "A body goes and turns with no gravity, its Linear and Angular Damp %d, Damp Mode %s." % [damp, (mode[0] as String).capitalize()], {"place": {"within": 0.1}, "turn": {"within": 4.0}})
			watch(_rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"gravity_scale": 0.0, "linear_velocity": Vector3(4, 1, 0), "angular_velocity": Vector3(0, 2, 0),
				"linear_damp": damp, "angular_damp": damp, "linear_damp_mode": mode[1], "angular_damp_mode": mode[1]}), "place turn")


const PUSHES := {
	"central_impulse": [Vector3(3, 2, 0), Vector3.ZERO], "impulse": [Vector3(0, 0, 2), Vector3(0.5, 0, 0)], "torque_impulse": [Vector3(0, 0.5, 0), Vector3.ZERO],
	"central_force": [Vector3(6, 0, 0), Vector3.ZERO], "force": [Vector3(0, 0, 3), Vector3(0.5, 0, 0)], "torque": [Vector3(0, 1, 0), Vector3.ZERO],
	"velocity": [Vector3(2, 1, 0), Vector3.ZERO], "place": [Vector3(3, 2, 1), Vector3.ZERO]}


func _pushes() -> void:
	for how: String in PUSHES:
		for other in [false, true]:
			scenario("%s_on_%s" % [how, "another" if other else "itself"], 1.5, "A script gives %s body of 2 kg a %s after half a second." % ["another" if other else "its own", how.replace("_", " ")])
			var one := _rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"gravity_scale": 0.0, "mass": 2.0})
			var values := {"how": how, "push": PUSHES[how][0], "where": PUSHES[how][1], "at": 30}
			script(one, "crate", {} if other else values)
			if other:
				values.target = one
				script(add(Node3D.new(), "Pusher"), "pusher", values)
			watch(one, "place turn")
	scenario("made_lopsided_and_pushed", 1.5, "A script makes a scene whose body has its shape off its middle, and that pushes itself at a point two ticks later.")
	watch(script(add(Node3D.new(), "Rafter"), "rafter"), "at turned")
	for how: Array in [["as_made", "nothing else"], ["shape_off", "one is disabled for a while"], ["shape_moved", "one is elsewhere for a while"], ["larger", "one is a larger one for a while"],
			["woken", "it's off for a while"], ["hinged", "it's on a hinge"]]:
		scenario("lopsided_%s" % how[0], 1.2, "A body of two boxes, whose weight isn't about its middle, goes and turns: %s." % how[1])
		var lopsided := _rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"gravity_scale": 0.0, "mass": 2.0}, Vector3(0, 30, 0))
		hold(lopsided, box(Vector3.ONE), Vector3(2, 0, 0))
		hold(lopsided, box(Vector3(3, 1, 1)), Vector3(-1, 0, 0)).disabled = true
		# (What is off goes off a tick later in the match: so slowly that a tick of it is little)
		var slowly := 0.3 if how[0] == "woken" else 1.0
		script(lopsided, "lopsided", {"push": Vector3(1, 0, 2) * slowly, "turn": Vector3(0, 3, 0) * slowly, "how": ["as_made", "shape_off", "shape_moved", "larger"].find(how[0])})
		watch(lopsided, "place turn goes turns")
		if how[0] == "woken":
			script(add(Node3D.new(), "Waker"), "waker", {"body": lopsided})
		if how[0] == "hinged":
			var post := body(StaticBody3D.new(), "Post", box(Vector3.ONE), Vector3(0, -6, 0))
			var hinge := add(HingeJoint3D.new(), "Hinge") as HingeJoint3D
			hinge.rotation_degrees = Vector3(-90, 0, 0)
			hinge.node_a = hinge.get_path_to(post)
			hinge.node_b = hinge.get_path_to(lopsided)
	scenario("spin_on_itself", 1.5, "A script sets its body's angular velocity after half a second.")
	watch(script(_rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"gravity_scale": 0.0}), "crate", {"how": "spin", "push": Vector3(0, 3, 0), "at": 30}), "place turn")
	scenario("turn_on_itself", 1.5, "A script sets its body's rotation after half a second.")
	watch(script(_rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"gravity_scale": 0.0}), "crate", {"how": "turn", "push": Vector3(0, 1, 0), "at": 30}), "place turn")
	scenario("impulse_on_a_turned_body", 1.5, "An impulse off the middle of a body that is turned: where it's given is an offset in the world.")
	watch(script(_rigid("Body", box(Vector3(2, 1, 0.5)), Vector3.ZERO, {"gravity_scale": 0.0}, Vector3(0, 60, 0)), "crate", {"how": "impulse", "push": Vector3(0, 0, 1), "where": Vector3(1, 0, 0), "at": 30}), "place turn")


func _settings() -> void:
	for scale: Array in [["0", 0.0], ["half", 0.5], ["up", -1.0]]:
		scenario("gravity_scale_%s" % scale[0], 1.0, "A body with a Gravity Scale of %s." % scale[1])
		watch(_rigid("Body", ball(0.5), Vector3.ZERO, {"gravity_scale": scale[1]}), "place")
	scenario("locked_x", 1.5, "A body thrown at an angle with its linear x locked.")
	watch(_rigid("Body", ball(0.5), Vector3.ZERO, {"linear_velocity": Vector3(3, 3, 2), "axis_lock_linear_x": true}), "place")
	scenario("locked_turn", 2.0, "A tilted box with all angular axes locked falls onto a floor.", SOFT)
	ground()
	watch(_rigid("Body", box(Vector3.ONE), Vector3(0, 2, 0), {"axis_lock_angular_x": true, "axis_lock_angular_y": true, "axis_lock_angular_z": true}, Vector3(0, 0, 30)), "place turn")
	scenario("lock_rotation", 2.0, "A tilted box with Lock Rotation falls onto a floor.", SOFT)
	ground()
	watch(_rigid("Body", box(Vector3.ONE), Vector3(0, 2, 0), {"lock_rotation": true}, Vector3(0, 0, 30)), "place turn")
	for mode: Array in [["static", RigidBody3D.FREEZE_MODE_STATIC], ["kinematic", RigidBody3D.FREEZE_MODE_KINEMATIC]]:
		scenario("frozen_%s" % mode[0], 1.5, "A frozen body (Freeze Mode %s) hangs in the air, and a ball falls on it." % (mode[0] as String).capitalize(), SOFT)
		watch(_rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"freeze": true, "freeze_mode": mode[1]}), "place turn")
		watch(_rigid("Ball", ball(0.3), Vector3(0, 2, 0)), "place")
	scenario("starts_asleep", 1.5, "A body that starts asleep in the air (Sleeping on).")
	watch(_rigid("Body", ball(0.5), Vector3.ZERO, {"sleeping": true}), "place")
	scenario("thrown", 1.5, "A body thrown with a turn.", {"place": {"within": 0.1}})
	watch(_rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"linear_velocity": Vector3(4, 6, 0), "angular_velocity": Vector3(0, 0, 3)}), "place turn")
	scenario("spins_fast", 1.0, "A box is given a spin of 60 radians a second, and the project's Max Angular Velocity with Jolt is 40.", {"turn": {"within": 6.0}})
	jolts_own()
	watch(script(_rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"gravity_scale": 0.0, "angular_velocity": Vector3(0, 60, 0), "angular_damp_mode": RigidBody3D.DAMP_MODE_REPLACE}), "crate"), "turn turning")
	scenario("spins_long", 2.0, "A long box spins about an axis that isn't one of its own.")
	watch(_rigid("Body", box(Vector3(3, 0.5, 1)), Vector3.ZERO, {"gravity_scale": 0.0, "angular_velocity": Vector3(0, 3, 0.3), "angular_damp_mode": RigidBody3D.DAMP_MODE_REPLACE}), "place turn")
	scenario("center_of_mass", 1.5, "A body with a custom Center of Mass gets an impulse at its middle.")
	watch(script(_rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"gravity_scale": 0.0, "center_of_mass_mode": RigidBody3D.CENTER_OF_MASS_MODE_CUSTOM, "center_of_mass": Vector3(0.4, 0, 0)}), "crate", {"how": "impulse", "push": Vector3(0, 0, 1), "at": 12}), "place turn")
	scenario("custom_inertia", 1.5, "A body with an Inertia of its own gets a torque impulse.")
	watch(script(_rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"gravity_scale": 0.0, "inertia": Vector3(2, 2, 2)}), "crate", {"how": "torque_impulse", "push": Vector3(0, 1, 0), "at": 12}), "place turn")
	scenario("constant_force", 1.5, "A body with a Constant Force and a Constant Torque.")
	watch(_rigid("Body", box(Vector3.ONE), Vector3.ZERO, {"gravity_scale": 0.0, "constant_force": Vector3(2, 0, 0), "constant_torque": Vector3(0, 0.3, 0)}), "place turn")
	for ccd in [false, true]:
		scenario("fast_at_a_thin_wall%s" % ("_ccd" if ccd else ""), 0.7, "A ball at 60 m/s comes at a wall 10 cm thick, with Continuous CD %s." % ("on" if ccd else "off"), {"place": {"within": 0.5, "ticks": 2}})
		body(StaticBody3D.new(), "Wall", box(Vector3(0.1, 6, 6)), Vector3(5.2, 0, 0))
		watch(_rigid("Ball", ball(0.1), Vector3.ZERO, {"linear_velocity": Vector3(60, 0, 0), "gravity_scale": 0.0, "continuous_cd": ccd}), "place")


func _together() -> void:
	for masses: Array in [["1_1", 1.0, 1.0], ["1_5", 1.0, 5.0], ["5_1", 5.0, 1.0]]:
		scenario("hits_another_%s" % masses[0], 1.5, "A ball of %s kg hits one of %s kg that rests, with no gravity." % [masses[1], masses[2]], {"place": {"within": 0.1, "ticks": 2}})
		watch(_rigid("Ball", ball(0.5), Vector3.ZERO, {"gravity_scale": 0.0, "mass": masses[1], "linear_velocity": Vector3(4, 0, 0)}), "place")
		watch(_rigid("Other", ball(0.5), Vector3(3, 0, 0), {"gravity_scale": 0.0, "mass": masses[2]}), "place")
	scenario("stack_stands", 3.0, "A stack of four boxes stands.")
	ground()
	for i in 4:
		watch(_rigid("Box%d" % i, box(Vector3.ONE), Vector3(0, 0.5 + i, 0)), "place turn")
	scenario("pushed_by_a_door", 2.0, "A door that goes along pushes a crate over the floor.", {"place": {"within": 0.08, "ticks": 2}})
	ground()
	script(body(AnimatableBody3D.new(), "Door", box(Vector3(0.5, 2, 2)), Vector3(-1.5, 1.05, 0)), "mover", {"way": Vector3(1.5, 0, 0)})
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 0.5, 0)), "place turn")
	scenario("rides_a_platform", 2.0, "A crate lies on a platform that goes along at 1 m/s.", {"place": {"within": 0.1, "ticks": 2}})
	script(body(AnimatableBody3D.new(), "Platform", box(Vector3(4, 0.5, 4)), Vector3(0, -0.25, 0)), "mover", {"way": Vector3(1, 0, 0)})
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 0.5, 0)), "place turn")
	scenario("rides_a_lift", 2.0, "A crate lies on a lift that goes up at 1 m/s.")
	script(body(AnimatableBody3D.new(), "Lift", box(Vector3(4, 0.5, 4)), Vector3(0, -0.25, 0)), "mover", {"way": Vector3(0, 1, 0)})
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 0.5, 0)), "place turn")
	scenario("on_a_conveyor", 2.0, "A crate lies on a StaticBody3D with a Constant Linear Velocity.", {"place": {"within": 0.1, "ticks": 2}})
	ground().constant_linear_velocity = Vector3(1, 0, 0)
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 0.5, 0)), "place")
	scenario("slides_onto_a_conveyor", 1.8, "A crate slides from a floor onto a belt that goes back.", {"place": {"within": 0.1, "ticks": 2}})
	ground()
	body(StaticBody3D.new(), "Belt", box(Vector3(20, 0.5, 4)), Vector3(12, -0.24, 0)).constant_linear_velocity = Vector3(-2, 0, 0)
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0.6, 0.52, 0), {"linear_velocity": Vector3(5, 0, 0), "physics_material_override": _of(0.3, 0)}), "place")
	scenario("on_a_slanted_conveyor", 2.0, "A crate on a ramp of 15 degrees whose belt goes up it.", {"place": {"within": 0.1, "ticks": 2}})
	ramp(Vector3(-10, 0, 0), 15.0).constant_linear_velocity = Vector3(1.5, 0, 0).rotated(Vector3(0, 0, 1), deg_to_rad(15.0))
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(-5, 0, 0) + Vector3(0, tan(deg_to_rad(15.0)) * 5.0 + 0.5 / cos(deg_to_rad(15.0)) + 0.01, 0), {}, Vector3(0, 0, 15)), "place")
	scenario("falls_on_a_belt_that_goes_up", 1.5, "A crate falls on a StaticBody3D whose Constant Linear Velocity is up.", {"place": {"within": 0.1, "ticks": 2}})
	ground().constant_linear_velocity = Vector3(0, 4, 0)
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 1.5, 0)), "place")
	scenario("on_a_belt_that_starts", 4.0, "A crate that has come to rest lies on a belt that starts after 1.7 s, and stops after 3.", {"place": {"within": 0.1, "ticks": 2}})
	script(body(AnimatableBody3D.new(), "Belt", box(Vector3(12, 0.5, 4)), Vector3(0, -0.25, 0)), "belt", {"run": Vector3(1, 0, 0), "on_at": 100, "off_at": 180})
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 0.5, 0)), "place")
	scenario("on_a_belt_that_starts_awake", 3.0, "...and one whose Can Sleep is off.", {"place": {"within": 0.1, "ticks": 2}})
	script(body(AnimatableBody3D.new(), "Belt", box(Vector3(12, 0.5, 4)), Vector3(0, -0.25, 0)), "belt", {"run": Vector3(1, 0, 0), "on_at": 100, "off_at": 150})
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 0.5, 0), {"can_sleep": false}), "place")
	scenario("on_a_belt_that_moves", 2.0, "A crate on a belt that goes along itself, the other way.", {"place": {"within": 0.1, "ticks": 2}})
	script(body(AnimatableBody3D.new(), "Belt", box(Vector3(12, 0.5, 4)), Vector3(0, -0.25, 0)), "belt", {"run": Vector3(1, 0, 0), "way": Vector3(-0.5, 0, 0)})
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 0.5, 0)), "place")
	# (Jolt turns it once it goes as fast as the belt, and Box3D from the first)
	scenario("on_a_turning_belt", 2.0, "A crate on a StaticBody3D with a Constant Angular Velocity.", {"place": {"within": 0.12, "ticks": 2}, "turn": {"within": 15.0, "ticks": 2}})
	ground().constant_angular_velocity = Vector3(0, 1.5, 0)
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(1.5, 0.5, 0)), "place turn")
	scenario("on_a_turning_belt_middle", 2.0, "...and one at its middle.", {"place": {"within": 0.1, "ticks": 2}, "turn": {"within": 6.0, "ticks": 2}})
	ground().constant_angular_velocity = Vector3(0, 1.5, 0)
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 0.5, 0)), "place turn")
	scenario("on_a_conveyor_of_triangles", 2.0, "A crate on a conveyor belt whose shape is a triangle mesh.", {"place": {"within": 0.1, "ticks": 2}})
	var made_of := ConcavePolygonShape3D.new()
	made_of.set_faces(PackedVector3Array([Vector3(-20, 0, -5), Vector3(20, 0, -5), Vector3(20, 0, 5), Vector3(-20, 0, -5), Vector3(20, 0, 5), Vector3(-20, 0, 5)]))
	body(StaticBody3D.new(), "Belt", made_of, Vector3.ZERO).constant_linear_velocity = Vector3(1, 0, 0)
	watch(_rigid("Crate", box(Vector3.ONE), Vector3(0, 0.5, 0)), "place")
	scenario("counts_touches", 1.6, "A ball that bounces counts what it touches by body_entered (Contact Monitor on).", {"count": {"ticks": 4}})
	ground()
	watch(script(_rigid("Ball", ball(0.5), Vector3(0, 2, 0), {"contact_monitor": true, "max_contacts_reported": 4, "physics_material_override": _of(1, 0.6)}), "crate"), "touched")
	scenario("lands_on_a_mesh", 2.0, "A box falls onto a floor that is a triangle mesh.", SOFT)
	var mesh := ConcavePolygonShape3D.new()
	mesh.set_faces(PackedVector3Array([Vector3(-9, 0, -9), Vector3(9, 0, -9), Vector3(9, 0, 9), Vector3(-9, 0, -9), Vector3(9, 0, 9), Vector3(-9, 0, 9)]))
	body(StaticBody3D.new(), "Mesh", mesh, Vector3.ZERO)
	watch(_rigid("Box", box(Vector3.ONE), Vector3(2, 2, 1)), "place turn")
	scenario("lands_on_a_height_map", 2.0, "A ball falls onto a height map and rolls to its low side.", {"place": {"within": 0.15, "ticks": 2}})
	var map := HeightMapShape3D.new()
	map.map_width = 5
	map.map_depth = 5
	var heights := PackedFloat32Array()
	for i in 25:
		heights.append((i % 5) * 0.3)
	map.map_data = heights
	body(StaticBody3D.new(), "Map", map, Vector3.ZERO)
	watch(_rigid("Ball", ball(0.3), Vector3(0.5, 2, 0.4)), "place")
