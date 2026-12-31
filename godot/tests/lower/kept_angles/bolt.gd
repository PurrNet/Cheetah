class_name Bolt
extends SimulatedIdentity

# Reads the angles it was made with: kept

var heading := 0.0


#@simulate
func _fly(_delta: float) -> void:
	heading = rotation.y
