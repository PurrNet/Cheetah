class_name TugSystems
extends SimulatedSystem


static func _ready() -> void:
	Simulated.on(Simulated.tick, pull).before(Stages.PHYSICS)


static func pull(rb: SimulatedRigidBody3D) -> void:
	rb.apply_central_force(Vector3.UP * rb.mass)
	rb.apply_impulse(Vector3.UP, Vector3.RIGHT)
	rb.apply_torque(Vector3.UP)
