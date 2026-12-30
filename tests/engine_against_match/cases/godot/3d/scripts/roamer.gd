class_name Roamer
extends SimulatedIdentity

# Moves itself in one of the ways a Node3D has, under whatever parent the scene gives it

@export var how := ""
@export var amount := Vector3.ZERO
@export var goal: Node3D
var ahead := Vector3.ZERO
var there := Vector3.ZERO


#@simulate
func _step(delta: float) -> void:
	if how == "position":
		position += amount * delta
	elif how == "global_position":
		global_position += amount * delta
	elif how == "translate":
		translate(amount * delta)
	elif how == "translate_object_local":
		translate_object_local(amount * delta)
	elif how == "global_translate":
		global_translate(amount * delta)
	elif how == "rotate":
		rotate(Vector3.UP, amount.y * delta)
	elif how == "rotate_x":
		rotate_x(amount.x * delta)
	elif how == "rotate_object_local":
		rotate_object_local(Vector3.RIGHT, amount.x * delta)
	elif how == "global_rotation":
		global_rotation += amount * delta
	elif how == "look_at":
		look_at(goal.global_position)
	elif how == "forward":
		position += -transform.basis.z * amount.z * delta
	elif how == "global_forward":
		global_position += -global_transform.basis.z * amount.z * delta
	ahead = -global_transform.basis.z
	there = to_global(Vector3(1, 0, 0))
