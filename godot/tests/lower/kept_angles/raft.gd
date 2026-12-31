class_name Raft
extends SimulatedAnimatableBody3D

# A body's: kept

var tilt := 0.0


#@simulate
func _rock(delta: float) -> void:
	rotation.z += delta
	tilt = rotation.z
	global_rotation.y += delta
