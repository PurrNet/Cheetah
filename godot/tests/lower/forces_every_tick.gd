# Godot's own takes a state, and a tick takes its length: they can't be one function
extends SimulatedRigidBody3D


#@simulate
func _integrate_forces(state: PhysicsDirectBodyState3D) -> void:
	state.apply_central_force(Vector3.UP * 20.0)
