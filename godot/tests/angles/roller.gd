class_name RigRoller
extends SimulatedIdentity

# Test-only: a wheel that rolls by an angle of its own, or a door that counts its rounds

@export var by := Vector3.ZERO
var ticks := 0
var rounds := 0
var angles := Vector3.ZERO


#@simulate
func _roll(delta: float) -> void:
	rotation += by * delta
	if rotation_degrees.y >= 360.0:
		rotation_degrees -= Vector3(0, 360, 0)
		rounds += 1
	ticks += 1
	angles = rotation
