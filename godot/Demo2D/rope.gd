extends Line2D

# Draws a line between two nodes every frame, for the pendulum's rope and the spring.

@export var from: Node2D
@export var to: Node2D


func _process(_delta: float) -> void:
	if from and to:
		points = PackedVector2Array([from.global_position, to.global_position])
