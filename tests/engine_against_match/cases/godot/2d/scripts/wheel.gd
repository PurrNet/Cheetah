class_name Wheel
extends SimulatedIdentity2D

# Rolls by its `rotation`, and counts its rounds by an angle of its `rotation_degrees`

var angle := 0.0
var rounds := 0


#@simulate
func _roll(delta: float) -> void:
	rotation += 5.0 * delta
	angle = rotation
	rounds = floori(rotation_degrees / 360.0)
