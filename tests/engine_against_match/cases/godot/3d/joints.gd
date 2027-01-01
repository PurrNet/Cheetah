## Joints: a post that stands still and an arm that hangs or turns on it, with nothing else about
extends "res://harness/cases_3d.gd"

const PI_2 := PI / 2


func _post(name := "Post", at := Vector3.ZERO) -> StaticBody3D:
	return body(StaticBody3D.new(), name, box(Vector3(0.2, 0.2, 0.2)), at) as StaticBody3D


# A box 2 m long that begins at `at` and goes along +x
func _arm(at := Vector3.ZERO, name := "Arm", falls := true) -> RigidBody3D:
	var arm := body(RigidBody3D.new(), name, box(Vector3(2, 0.2, 0.2)), at + Vector3(1.2, 0, 0)) as RigidBody3D
	arm.gravity_scale = 1.0 if falls else 0.0
	return arm


func _joint(joint: Joint3D, a: Node, b: Node, at := Vector3.ZERO, turned := Vector3.ZERO, name := "Joint") -> Joint3D:
	add(joint, name)
	joint.position = at
	joint.rotation_degrees = turned
	if a:
		joint.node_a = joint.get_path_to(a)
	if b:
		joint.node_b = joint.get_path_to(b)
	return joint


# What a swing may be apart: each solver loses speed of its own
const SWINGS := {"place": {"within": 0.12, "ticks": 2}, "turn": {"within": 6.0, "ticks": 2}}
# ...and what comes against a limit: Godot's give way by up to 7 degrees, to a fall and to a motor
const STOPS := {"place": {"within": 0.2, "ticks": 2}, "turn": {"within": 10.0, "ticks": 2}}


func cases() -> void:
	_pins()
	_hinges()
	_sliders()
	_cones()
	_six()


func _pins() -> void:
	scenario("pin_swings", 2.0, "An arm held at its end by a PinJoint3D falls and swings.", SWINGS)
	_joint(PinJoint3D.new(), _post(), watched(_arm()))
	scenario("pin_to_the_world", 2.0, "An arm held by a PinJoint3D whose Node A is empty, so by the world.", SWINGS)
	_joint(PinJoint3D.new(), null, watched(_arm()))
	scenario("pin_node_b_empty", 2.0, "An arm held by a PinJoint3D whose Node B is empty.", SWINGS)
	_joint(PinJoint3D.new(), watched(_arm()), null)
	scenario("pin_chain", 1.5, "Three arms, each held by a PinJoint3D at the end of the one before.", {"place": {"within": 0.3, "ticks": 3}, "turn": {"within": 15.0, "ticks": 3}})
	var last: Node = _post()
	for i in 3:
		var arm := _arm(Vector3(2.4 * i, 0, 0), "Arm%d" % i)
		watch(arm, "place")
		_joint(PinJoint3D.new(), last, arm, Vector3(2.4 * i, 0, 0), Vector3.ZERO, "Joint%d" % i)
		last = arm


func watched(node: Node) -> Node:
	watch(node, "place turn")
	return node


# `limits` in degrees, `motor` in radians a second
func _hinge(a: Node, b: Node, limits := [], motor := 0.0, turned := Vector3.ZERO) -> HingeJoint3D:
	var hinge := _joint(HingeJoint3D.new(), a, b, Vector3.ZERO, turned) as HingeJoint3D
	if limits:
		hinge.set_flag(HingeJoint3D.FLAG_USE_LIMIT, true)
		hinge.set_param(HingeJoint3D.PARAM_LIMIT_LOWER, deg_to_rad(limits[0]))
		hinge.set_param(HingeJoint3D.PARAM_LIMIT_UPPER, deg_to_rad(limits[1]))
	if motor:
		hinge.set_flag(HingeJoint3D.FLAG_ENABLE_MOTOR, true)
		hinge.set_param(HingeJoint3D.PARAM_MOTOR_TARGET_VELOCITY, motor)
		hinge.set_param(HingeJoint3D.PARAM_MOTOR_MAX_IMPULSE, 100)
	return hinge


func _hinges() -> void:
	scenario("hinge_swings", 2.0, "An arm on a HingeJoint3D about z falls and swings.", SWINGS)
	_hinge(_post(), watched(_arm()))
	for limits: Array in [[-6, 70], [-70, 6], [-45, 45], [-200, 30]]:
		scenario("hinge_limits_%s" % "_".join(limits).replace("-", "m"), 2.0, "An arm on a HingeJoint3D with limits of %d and %d degrees falls against one." % limits, STOPS)
		_hinge(_post(), watched(_arm()), limits)
		scenario("hinge_limits_swapped_%s" % "_".join(limits).replace("-", "m"), 2.0, "The same with the arm as Node A: limits of %d and %d degrees." % limits, STOPS)
		_hinge(watched(_arm()), _post(), limits)
	for motor in [1.0, -1.0]:
		scenario("hinge_motor_%s" % ("up" if motor > 0 else "down"), 1.5, "A HingeJoint3D's motor turns an arm at %s radians a second, with no gravity." % motor, {"turn": {"within": 6.0, "ticks": 2}, "place": {"within": 0.1, "ticks": 2}})
		_hinge(_post(), watched(_arm(Vector3.ZERO, "Arm", false)), [], motor)
	scenario("hinge_motor_with_limits", 2.5, "A HingeJoint3D's motor turns an arm until its limit of 60 degrees.", STOPS)
	_hinge(_post(), watched(_arm(Vector3.ZERO, "Arm", false)), [-60, 60], 1.0)
	scenario("hinge_door", 1.5, "A door, on a HingeJoint3D turned so that its z is up, is pushed open.", {"turn": {"within": 6.0, "ticks": 2}, "place": {"within": 0.12, "ticks": 2}})
	_hinge(_post(), watched(script(_arm(Vector3.ZERO, "Arm", false), "crate", {"how": "central_impulse", "push": Vector3(0, 0, 1), "at": 10})), [-90, 90], 0.0, Vector3(-90, 0, 0))


func _sliders() -> void:
	for limits: Array in [[-1, 2], [-2, 1], [0, 1.5]]:
		scenario("slider_limits_%s" % ("%s_%s" % limits).replace("-", "m").replace(".", ""), 2.0, "A box slides down along a SliderJoint3D whose x is down, with linear limits of %s and %s." % limits, {"place": {"within": 0.12, "ticks": 3}, "turn": {"within": 6.0}})
		var slider := _joint(SliderJoint3D.new(), _post(), watched(body(RigidBody3D.new(), "Box", box(Vector3(0.4, 0.4, 0.4)), Vector3(0, -0.5, 0))), Vector3(0, -0.5, 0), Vector3(0, 0, -90)) as SliderJoint3D
		slider.set_param(SliderJoint3D.PARAM_LINEAR_LIMIT_LOWER, limits[0])
		slider.set_param(SliderJoint3D.PARAM_LINEAR_LIMIT_UPPER, limits[1])


func _cones() -> void:
	for span in [20, 45, 80]:
		scenario("cone_swing_%d" % span, 2.0, "An arm on a ConeTwistJoint3D with a Swing Span of %d degrees falls." % span, {"place": {"within": 0.2, "ticks": 3}, "turn": {"within": 10.0, "ticks": 3}})
		var cone := _joint(ConeTwistJoint3D.new(), _post(), watched(_arm())) as ConeTwistJoint3D
		cone.set_param(ConeTwistJoint3D.PARAM_SWING_SPAN, deg_to_rad(span))
		cone.set_param(ConeTwistJoint3D.PARAM_TWIST_SPAN, deg_to_rad(30))


# A 6DOF joint with every axis locked, but those in `free`: "ly" is linear y, "az" angular z, each [lower, upper]
func _six_of(a: Node, b: Node, free := {}, at := Vector3.ZERO) -> Generic6DOFJoint3D:
	var six := _joint(Generic6DOFJoint3D.new(), a, b, at) as Generic6DOFJoint3D
	for axis in ["x", "y", "z"]:
		for kind in ["linear", "angular"]:
			var its: Variant = free.get(kind[0] + axis)
			var limit: String = "%s_limit_%s/" % [kind, axis]
			six.set(limit + "enabled", its == null or not its.is_empty())
			for end: Array in [["lower", 0], ["upper", 1]]:
				six.set(limit + end[0] + ("_distance" if kind == "linear" else "_angle"), its[end[1]] if its else 0.0)
	return six


func _six() -> void:
	scenario("six_weld", 1.5, "An arm on a Generic6DOFJoint3D with every axis locked stays.", {"place": {"within": 0.1}, "turn": {"within": 5.0}})
	_six_of(_post(), watched(_arm()))
	for limits: Array in [[-10, 60], [-60, 10]]:
		scenario("six_hinge_%s" % "_".join(limits).replace("-", "m"), 2.0, "An arm on a Generic6DOFJoint3D that turns about z between %d and %d degrees falls." % limits, STOPS)
		_six_of(_post(), watched(_arm()), {"az": [deg_to_rad(limits[0]), deg_to_rad(limits[1])]})
	for limits: Array in [[-2, 0.5], [-0.5, 2]]:
		scenario("six_slider_%s" % ("%s_%s" % limits).replace("-", "m").replace(".", ""), 2.0, "An arm on a Generic6DOFJoint3D that slides along y between %s and %s falls." % limits, {"place": {"within": 0.12, "ticks": 3}, "turn": {"within": 5.0}})
		_six_of(_post(), watched(_arm()), {"ly": limits})
	for speed in [1.0, -1.0]:
		scenario("six_slider_motor_%s" % ("up" if speed > 0 else "down"), 1.5, "A Generic6DOFJoint3D's motor moves an arm along y at %s m/s, with no gravity." % speed, {"place": {"within": 0.12, "ticks": 2}, "turn": {"within": 5.0}})
		var six := _six_of(_post(), watched(_arm(Vector3.ZERO, "Arm", false)), {"ly": []})
		six.set("linear_motor_y/enabled", true)
		six.set("linear_motor_y/target_velocity", speed)
		six.set("linear_motor_y/force_limit", 100.0)
		scenario("six_hinge_motor_%s" % ("up" if speed > 0 else "down"), 1.5, "A Generic6DOFJoint3D's motor turns an arm about z at %s radians a second, with no gravity." % speed, SWINGS)
		six = _six_of(_post(), watched(_arm(Vector3.ZERO, "Arm", false)), {"az": []})
		six.set("angular_motor_z/enabled", true)
		six.set("angular_motor_z/target_velocity", speed)
		six.set("angular_motor_z/force_limit", 100.0)
	scenario("six_spring", 2.0, "A box on a Generic6DOFJoint3D with a spring along y hangs and swings.", {"place": {"within": 0.2, "ticks": 4}, "turn": {"within": 5.0}})
	var spring := _six_of(_post(), watched(body(RigidBody3D.new(), "Box", box(Vector3(0.4, 0.4, 0.4)), Vector3(0, -1, 0))), {"ly": []}, Vector3(0, -1, 0))
	spring.set("linear_spring_y/enabled", true)
	spring.set("linear_spring_y/stiffness", 40.0)
	spring.set("linear_spring_y/damping", 2.0)
	if "linear_drive_y/force_limit" in spring:   # from Godot 4.8 on
		_drives()
	for rest in [30, -30]:
		scenario("six_hinge_spring_%s" % str(rest).replace("-", "m"), 2.0, "A Generic6DOFJoint3D's spring turns an arm about z to %d degrees, with no gravity." % rest, {"place": {"within": 0.2, "ticks": 4}, "turn": {"within": 10.0, "ticks": 4}})
		spring = _six_of(_post(), watched(_arm(Vector3.ZERO, "Arm", false)), {"az": []})
		spring.set("angular_spring_z/enabled", true)
		spring.set("angular_spring_z/stiffness", 20.0)
		spring.set("angular_spring_z/damping", 2.0)
		spring.set("angular_spring_z/equilibrium_point", deg_to_rad(rest))


# A Drive's limit is the most that the motor and the spring give, whatever the motor's own says
func _drives() -> void:
	scenario("six_drive_over_motor", 1.5, "A Generic6DOFJoint3D's motor moves an arm along y by its Drive's Force Limit, with a Force Limit of its own of 0.", {"place": {"within": 0.12, "ticks": 2}, "turn": {"within": 5.0}})
	jolts_own()
	var six := _six_of(_post(), watched(_arm(Vector3.ZERO, "Arm", false)), {"ly": []})
	six.set("linear_motor_y/enabled", true)
	six.set("linear_motor_y/target_velocity", 1.0)
	six.set("linear_drive_y/force_limit", 100.0)
	scenario("six_drive_weak_motor", 1.5, "...with a Drive of 1 newton, which takes the whole time to bring it up to speed.", {"place": {"within": 0.12, "ticks": 2}, "turn": {"within": 5.0}})
	jolts_own()
	six = _six_of(_post(), watched(_arm(Vector3.ZERO, "Arm", false)), {"ly": []})
	six.set("linear_motor_y/enabled", true)
	six.set("linear_motor_y/target_velocity", 2.0)
	six.set("linear_motor_y/force_limit", 100.0)
	six.set("linear_drive_y/force_limit", 1.0)
	scenario("six_drive_weak_hinge_motor", 1.5, "...and one that turns it about z with a Torque Limit of 1.", SWINGS)
	jolts_own()
	six = _six_of(_post(), watched(_arm(Vector3.ZERO, "Arm", false)), {"az": []})
	six.set("angular_motor_z/enabled", true)
	six.set("angular_motor_z/target_velocity", 2.0)
	six.set("angular_drive_z/torque_limit", 1.0)
	scenario("six_drive_weak_spring", 1.5, "A box on a spring that holds 5 newtons at most, half of what it weighs.", {"place": {"within": 0.2, "ticks": 4}, "turn": {"within": 5.0}})
	jolts_own()
	six = _six_of(_post(), watched(body(RigidBody3D.new(), "Box", box(Vector3(0.4, 0.4, 0.4)), Vector3(0, -1, 0))), {"ly": []}, Vector3(0, -1, 0))
	six.set("linear_spring_y/enabled", true)
	six.set("linear_spring_y/stiffness", 40.0)
	six.set("linear_spring_y/damping", 2.0)
	six.set("linear_drive_y/force_limit", 5.0)
	scenario("six_drive_weak_hinge_spring", 1.5, "A spring that turns an arm about z to 60 degrees with a Torque Limit of 1, with no gravity.", {"place": {"within": 0.2, "ticks": 4}, "turn": {"within": 10.0, "ticks": 4}})
	jolts_own()
	six = _six_of(_post(), watched(_arm(Vector3.ZERO, "Arm", false)), {"az": []})
	six.set("angular_spring_z/enabled", true)
	six.set("angular_spring_z/stiffness", 20.0)
	six.set("angular_spring_z/damping", 2.0)
	six.set("angular_spring_z/equilibrium_point", deg_to_rad(60))
	six.set("angular_drive_z/torque_limit", 1.0)
