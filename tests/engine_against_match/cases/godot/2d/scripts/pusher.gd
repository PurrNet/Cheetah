class_name Pusher
extends SimulatedIdentity2D

# Pushes another body at the tick `at`, in one of the ways there are

@export var target: Crate
@export var how := ""
@export var push := Vector2.ZERO
@export var where := Vector2.ZERO
@export var spin := 0.0
@export var at := 1
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks < at or target == null:
		return
	if how == "central_force":
		target.apply_central_force(push)
	elif how == "force":
		target.apply_force(push, where)
	elif how == "torque":
		target.apply_torque(spin)
	elif ticks == at:
		if how == "central_impulse":
			target.apply_central_impulse(push)
		elif how == "impulse":
			target.apply_impulse(push, where)
		elif how == "torque_impulse":
			target.apply_torque_impulse(spin)
		elif how == "velocity":
			target.linear_velocity = push
		elif how == "place":
			target.position = push
