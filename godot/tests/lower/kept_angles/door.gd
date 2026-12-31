class_name Door
extends SimulatedIdentity

# Reads what it set: kept

var rounds := 0


#@simulate
func _turn(delta: float) -> void:
	rotation_degrees.y += 360.0 * delta
	if rotation_degrees.y >= 360.0:
		rotation_degrees.y -= 360.0
		rounds += 1
