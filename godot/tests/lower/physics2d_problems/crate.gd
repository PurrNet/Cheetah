class_name Crate2D
extends SimulatedRigidBody2D

# What a simulated RigidBody2D can't do: a character's move_and_slide and floor, a force with nothing to push by, an
# impulse that isn't a Vector2, its transform whole


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	move_and_slide()
	if is_on_floor():
		apply_force()
	apply_central_impulse(3.0)
	var t := global_transform
