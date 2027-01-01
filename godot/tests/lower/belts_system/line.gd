class_name RollerLine
extends SimulatedSystem

# A belt's speed from a system, of each node it takes


#@simulate
static func run(roller: Roller, _delta: float) -> void:
	roller.constant_linear_velocity = Vector3(roller.speed, 0, 0)
	if roller.constant_angular_velocity.y == 0.0:
		roller.constant_angular_velocity.y += 1.0


#@simulate
static func stop(body: SimulatedAnimatableBody3D) -> void:
	if body.constant_linear_velocity.x > 9.0:
		body.constant_linear_velocity = Vector3.ZERO
