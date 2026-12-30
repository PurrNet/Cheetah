class_name Runner
extends Walker

signal bumped(at: Vector3)

var bumps := 0


func _on_velocity_computed(safe_velocity: Vector3) -> void:
	safe_velocity.y = velocity.y
	super(safe_velocity)
	if is_on_wall():
		bumps += 1
		bumped.emit(position)
		agent.set_velocity_forced(Vector3.ZERO)
