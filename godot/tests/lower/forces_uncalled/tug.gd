class_name Tug
extends Ship


func _integrate_forces(state: PhysicsDirectBodyState3D) -> void:
	super._integrate_forces(state)
	state.apply_torque(Vector3.UP)
