class_name Dial
extends SimulatedIdentity

# Nodes under plain ones (plain_angles.plain) whose angles the match keeps: each is read and set on what the node is under,
# and stays what code set

@export var other: Dial
var seen := Vector3.ZERO
var asked := 0


func which() -> Dial:
	asked += 1
	return other


#@simulate
func _own(delta: float) -> void:
	rotation.y += delta
	rotation *= 2.0
	rotation_degrees = seen
	rotation_degrees.y -= 360.0
	seen = rotation
	seen.y = rotation_degrees.y
	quaternion = quaternion
	rotate_y(delta)
	global_rotation = seen


#@simulate
func _others(_delta: float) -> void:
	if other == null:
		return
	other.rotation = seen
	other.rotation += seen
	other.rotation_degrees.x /= 2.0
	which().rotation.y -= 1.0
	seen = other.rotation
	seen = which().rotation_degrees
