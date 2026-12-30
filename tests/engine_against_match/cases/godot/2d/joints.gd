## Joints: a post that stands still and an arm that hangs or turns on it, with nothing else about
extends "res://harness/cases_2d.gd"

# What a swing may be apart: each solver loses speed of its own
const SWINGS := {"place": {"within": 8.0, "ticks": 2}, "turn": {"within": 6.0, "ticks": 2}}


func _post(at := Vector2.ZERO) -> StaticBody2D:
	return body(StaticBody2D.new(), "Post", box(Vector2(10, 10)), at) as StaticBody2D


# A box 100 px long that begins 10 px from `at` and goes along +x
func _arm(at := Vector2.ZERO, name := "Arm", falls := true, mass := 1.0) -> RigidBody2D:
	var arm := body(RigidBody2D.new(), name, box(Vector2(100, 10)), at + Vector2(60, 0)) as RigidBody2D
	arm.gravity_scale = 1.0 if falls else 0.0
	arm.mass = mass
	return arm


# One whose moment of inertia is 1. A limit and a motor of Godot's are only as strong as they should be for such: they
# are weaker by the moment of inertia
func _light() -> RigidBody2D:
	return _arm(Vector2.ZERO, "Arm", false, 12.0 / 10100.0)


func _joint(joint: Joint2D, a: Node, b: Node, at := Vector2.ZERO, name := "Joint") -> Joint2D:
	add(joint, name)
	joint.position = at
	if a:
		joint.node_a = joint.get_path_to(a)
	if b:
		joint.node_b = joint.get_path_to(b)
	return joint


# `limits` in degrees, `motor` in radians a second
func _pin(a: Node, b: Node, limits := [], motor := 0.0) -> PinJoint2D:
	var pin := _joint(PinJoint2D.new(), a, b) as PinJoint2D
	if limits:
		pin.angular_limit_enabled = true
		pin.angular_limit_lower = deg_to_rad(limits[0])
		pin.angular_limit_upper = deg_to_rad(limits[1])
	if motor:
		pin.motor_enabled = true
		pin.motor_target_velocity = motor
	return pin


func watched(node: Node) -> Node:
	watch(node, "place turn")
	return node


func cases() -> void:
	scenario("pin_swings", 2.0, "An arm held at its end by a PinJoint2D falls and swings.", SWINGS)
	_pin(_post(), watched(_arm()))
	scenario("pin_arm_first", 2.0, "The same with the arm as Node A.", SWINGS)
	_pin(watched(_arm()), _post())
	scenario("pin_chain", 1.5, "Three arms, each held by a PinJoint2D at the end of the one before.", {"place": {"within": 20.0, "ticks": 3}, "turn": {"within": 15.0, "ticks": 3}})
	var last: Node = _post()
	for i in 3:
		var arm := _arm(Vector2(120 * i, 0), "Arm%d" % i)
		watch(arm, "place")
		_joint(PinJoint2D.new(), last, arm, Vector2(120 * i, 0), "Joint%d" % i)
		last = arm
	for motor in [1.0, -1.0]:
		scenario("pin_motor_%s" % ("on" if motor > 0 else "back"), 1.5, "A PinJoint2D's motor turns an arm of 1 g at %s radians a second, with no gravity." % motor, SWINGS)
		_pin(_post(), watched(_light()), [], motor)
		scenario("pin_motor_%s_with_limits" % ("on" if motor > 0 else "back"), 2.0, "The same with limits of -30 and 60 degrees.", SWINGS)
		_pin(_post(), watched(_light()), [-30, 60], motor)
	scenario("pin_limits_of_1_kg", 2.0, "An arm of 1 kg on a PinJoint2D with limits of -45 and 45 degrees falls against one.", SWINGS)
	_pin(_post(), watched(_arm()), [-45, 45])
	scenario("pin_motor_of_1_kg", 1.5, "A PinJoint2D's motor turns an arm of 1 kg at 1 radian a second, with no gravity.", SWINGS)
	_pin(_post(), watched(_arm(Vector2.ZERO, "Arm", false)), [], 1.0)
	scenario("pin_wheel", 2.0, "A wheel on a PinJoint2D under a box rolls down a slope of 15 degrees.", {"place": {"within": 15.0, "ticks": 2}, "turn": {"within": 15.0, "ticks": 3}})
	ramp(Vector2.ZERO, 15)
	var axle := Vector2(cos(deg_to_rad(15)), -sin(deg_to_rad(15))) * 1500
	var wheel := body(RigidBody2D.new(), "Wheel", ball(20), axle + Vector2(axle.y, -axle.x).normalized() * 20) as RigidBody2D
	watch(wheel, "place turn")

	for offset in [0, 60]:
		scenario("groove_%d" % offset, 2.0, "A box on a GrooveJoint2D 150 px long falls along it, with an Initial Offset of %d." % offset, {"place": {"within": 8.0, "ticks": 3}, "turn": {"within": 6.0, "ticks": 2}})
		var groove := _joint(GrooveJoint2D.new(), _post(), watched(body(RigidBody2D.new(), "Box", box(Vector2(30, 30)), Vector2(0, offset)))) as GrooveJoint2D
		groove.length = 150.0
		groove.initial_offset = offset
	scenario("groove_slanted", 2.0, "A box slides along a GrooveJoint2D that is turned by 60 degrees.", {"place": {"within": 8.0, "ticks": 3}, "turn": {"within": 10.0, "ticks": 3}})
	var way := Vector2.DOWN.rotated(deg_to_rad(60))
	var slanted := _joint(GrooveJoint2D.new(), _post(), watched(body(RigidBody2D.new(), "Box", box(Vector2(30, 30)), way * 20))) as GrooveJoint2D
	slanted.rotation_degrees = 60
	slanted.length = 150.0
	slanted.initial_offset = 20.0
	for spring: Array in [["soft", 20.0, 1.0], ["stiff", 100.0, 1.0], ["damped", 20.0, 10.0], ["with_no_damping", 20.0, 0.0]]:
		scenario("spring_%s" % spring[0], 2.0, "A box hangs on a DampedSpringJoint2D 100 px long with a Stiffness of %s and a Damping of %s." % [spring[1], spring[2]], {"place": {"within": 12.0, "ticks": 3}, "turn": {"within": 6.0, "ticks": 2}})
		var hangs := _joint(DampedSpringJoint2D.new(), _post(), watched(body(RigidBody2D.new(), "Box", box(Vector2(30, 30)), Vector2(0, 100)))) as DampedSpringJoint2D
		hangs.length = 100.0
		hangs.stiffness = spring[1]
		hangs.damping = spring[2]
	scenario("spring_rest_length", 2.0, "A box on a DampedSpringJoint2D 100 px long whose Rest Length is 60, with no gravity.", {"place": {"within": 12.0, "ticks": 3}, "turn": {"within": 6.0, "ticks": 2}})
	var resting := body(RigidBody2D.new(), "Box", box(Vector2(30, 30)), Vector2(0, 100)) as RigidBody2D
	resting.gravity_scale = 0.0
	var pulls := _joint(DampedSpringJoint2D.new(), _post(), watched(resting)) as DampedSpringJoint2D
	pulls.length = 100.0
	pulls.rest_length = 60.0
	for off in [true, false]:
		scenario("pin_%s" % ("ignores_its_ends" if off else "ends_collide"), 1.5, "An arm on a PinJoint2D that lies in its post, with Disable Collision %s." % ("on" if off else "off"), SWINGS)
		var post := body(StaticBody2D.new(), "Post", box(Vector2(40, 40)), Vector2(0, 100))
		_joint(PinJoint2D.new(), post, watched(_arm()), Vector2.ZERO).disable_collision = off
