class_name Ball
extends SimulatedCharacterBody2D

#@simulate
func _step(delta: float) -> void:
	velocity.y -= 9.8 * delta
	move_and_slide()
