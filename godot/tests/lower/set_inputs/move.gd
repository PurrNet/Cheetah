class_name Move
extends SimulatedInput

var direction := Vector2.ZERO
var jump := false


func along(speed: float) -> Vector3:
	return Vector3(direction.x, 0.0, direction.y) * speed
