class_name Crate
extends SimulatedRigidBody3D

# A body that pushes itself at the tick `at`, in one of the ways there are, and counts what it touches

@export var how := ""
@export var push := Vector3.ZERO
@export var where := Vector3.ZERO
@export var at := 1
var ticks := 0
var touched := 0
var left := 0
var speed := 0.0
var turning := Vector3.ZERO
var onward := false


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	speed = linear_velocity.length()
	turning = angular_velocity
	onward = angular_velocity.z * linear_velocity.x < 0 # As a ball that rolls the way it goes
	if ticks < at:
		return
	if how == "central_force":
		apply_central_force(push)
	elif how == "force":
		apply_force(push, where)
	elif how == "torque":
		apply_torque(push)
	elif ticks == at:
		if how == "central_impulse":
			apply_central_impulse(push)
		elif how == "impulse":
			apply_impulse(push, where)
		elif how == "torque_impulse":
			apply_torque_impulse(push)
		elif how == "velocity":
			linear_velocity = push
		elif how == "spin":
			angular_velocity = push
		elif how == "place":
			position = push
		elif how == "turn":
			rotation = push


#@on(body_entered)
func _touched(_body: Node) -> void:
	touched += 1


#@on(body_exited)
func _parted(_body: Node) -> void:
	left += 1
