class_name Dial
extends SimulatedAnimatableBody2D

# Reads what it set: kept

var turned := 0.0


#@simulate
func _turn(delta: float) -> void:
	rotation += delta
	rotation_degrees -= 5.0
	turned = rotation
