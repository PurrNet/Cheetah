class_name Ship
extends SimulatedCharacterBody2D

# Turns, and goes where it faces: nothing is kept

var speed := 100.0


#@simulate
func _fly(delta: float) -> void:
	rotation += delta
	rotation_degrees += 5.0
	velocity = Vector2.RIGHT.rotated(rotation) * speed
	move_and_slide()
