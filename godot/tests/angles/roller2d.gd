class_name RigRoller2D
extends SimulatedIdentity2D

# Test-only: a wheel that rolls by an angle of its own, or a door that counts its rounds

@export var by := 0.0
var ticks := 0
var rounds := 0
var angles := 0.0


#@simulate
func _roll(delta: float) -> void:
	rotation += by * delta
	if rotation_degrees >= 360.0:
		rotation_degrees -= 360.0
		rounds += 1
	ticks += 1
	angles = rotation
