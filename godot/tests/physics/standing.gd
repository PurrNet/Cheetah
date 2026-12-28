class_name Standing
extends SimulatedCharacterBody3D

# Test-only: a character that only falls, on a Turner in purr_godot_physics (rig.tscn).

var grounded := false


#@simulate
func _step(delta: float) -> void:
	if not is_on_floor():
		velocity.y -= 9.8 * delta
	move_and_slide()
	grounded = is_on_floor()
