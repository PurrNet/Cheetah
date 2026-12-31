class_name Wheel
extends SimulatedIdentity2D

# Counts its rounds: kept

var other: Wheel
var rounds := 0


#@simulate
func _roll(delta: float) -> void:
	rotation += delta
	rounds = floori(rotation / TAU)
	rotate(delta)
	look_at(Vector2.ZERO)
	other.rotation_degrees -= 90.0
	other.rotate(delta)
	global_rotation = 1.0


#@on(spawned)
func _begin() -> void:
	other = self
