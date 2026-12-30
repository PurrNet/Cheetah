# Godot has no such call for a character, so this is one of its own
extends SimulatedCharacterBody3D


func _integrate_forces(push: Vector3) -> void:
	print(push)


#@simulate
func _walk(_delta: float) -> void:
	velocity.x = 1.0
	move_and_slide()
