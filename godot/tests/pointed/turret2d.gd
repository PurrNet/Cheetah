class_name RigTurret2D
extends SimulatedIdentity2D

# Test-only: a node code makes, with a field set to the marker under it (turret2d.tscn)

@export var spot: Marker2D
var seen := Vector2.ZERO


#@simulate
func _step(_delta: float) -> void:
	position.x += 0.0
	if spot != null:
		seen = spot.global_position
