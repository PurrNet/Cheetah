# The match runs this one every tick, whatever its name
class_name Rocket
extends SimulatedRigidBody3D


#@simulate
func _integrate_forces(_state) -> void:
	apply_central_force(Vector3.UP * 20.0)
