extends SimulatedRigidBody2D

var fuel := 3.0


func _integrate_forces(state: PhysicsDirectBodyState2D) -> void:
	state.apply_central_force(Vector2.UP * 20.0)


#@simulate
func _burn(delta: float) -> void:
	fuel -= delta
	apply_central_force(Vector2.UP * 20.0)
