# `_integrate_forces` is Godot's to call, of the bodies it moves itself
class_name Ship
extends SimulatedRigidBody3D

var fuel := 3.0


func _integrate_forces(state: PhysicsDirectBodyState3D) -> void:
	state.apply_central_force(Vector3.UP * 20.0)


#@simulate
func _burn(delta: float) -> void:
	fuel -= delta
	apply_central_force(Vector3.UP * 20.0)
