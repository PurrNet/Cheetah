class_name Conveyor
extends SimulatedAnimatableBody3D

# A body's constant velocities: its own, another's, those of a body with no script and those of all there are

@export var next: Conveyor
@export var floor_belt: StaticBody3D
@export var lift: AnimatableBody3D
var on := false
var fastest := 0.0


#@simulate
func _step(_delta: float) -> void:
	if on:
		constant_linear_velocity = Vector3(2, 0, 0)
	else:
		constant_linear_velocity.x *= 0.5
	self.constant_angular_velocity.y = 1
	set_deferred("constant_angular_velocity", Vector3.ZERO)
	fastest = maxf(fastest, constant_linear_velocity.length())
	next.constant_linear_velocity += next.constant_linear_velocity * 0.1
	next.constant_linear_velocity = constant_linear_velocity
	next.set_deferred("constant_linear_velocity", floor_belt.constant_linear_velocity)
	floor_belt.constant_linear_velocity.z = -lift.constant_angular_velocity.y
	lift.constant_angular_velocity = Vector3(0, 1, 0)
	for one: Conveyor in Simulated.find_all(Conveyor):
		if one.constant_linear_velocity.x > 5.0:
			one.constant_linear_velocity = Vector3.ZERO
	Simulated.view(func(): print(constant_linear_velocity, next.constant_linear_velocity))
