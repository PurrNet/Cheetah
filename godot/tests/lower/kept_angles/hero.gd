class_name Hero
extends SimulatedCharacterBody3D

# Godot works its angles out anew as it moves, right before it sets one: nothing is kept

signal landed


#@simulate
func _walk(_delta: float) -> void:
	move_and_slide()
	for i in get_slide_collision_count():
		if get_slide_collision(i).get_normal().y > 0.5:
			landed.emit()
	rotation.x = velocity.y * 0.3
