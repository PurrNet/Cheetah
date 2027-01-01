class_name Belt
extends SimulatedAnimatableBody3D

# A conveyor belt that begins to run after so many ticks, and stops

@export var run := Vector3.ZERO
@export var spin := Vector3.ZERO
@export var on_at := 1
@export var off_at := 100000
@export var way := Vector3.ZERO   # the body goes there itself too
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks == on_at:
		constant_linear_velocity = run
		constant_angular_velocity = spin
	if ticks == off_at:
		constant_linear_velocity = Vector3.ZERO
	if way != Vector3.ZERO:
		position += way * delta
