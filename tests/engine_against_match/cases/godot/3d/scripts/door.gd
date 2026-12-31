class_name Door
extends SimulatedIdentity

# Counts its rounds by an angle of its `rotation_degrees`

var rounds := 0
var angle := 0.0


#@simulate
func _turn(delta: float) -> void:
	rotation_degrees.y += 350.0 * delta
	if rotation_degrees.y >= 360.0:
		rotation_degrees.y -= 360.0
		rounds += 1
	angle = rotation_degrees.y
