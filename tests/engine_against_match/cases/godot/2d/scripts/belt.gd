class_name Belt
extends SimulatedAnimatableBody2D

# A conveyor belt that begins to run after so many ticks, and stops

@export var run := Vector2.ZERO
@export var spin := 0.0
@export var on_at := 1
@export var off_at := 100000
@export var way := Vector2.ZERO   # the body goes there itself too
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks == on_at:
		constant_linear_velocity = run
		constant_angular_velocity = spin
	if ticks == off_at:
		constant_linear_velocity = Vector2.ZERO
	if way != Vector2.ZERO:
		position += way * delta
