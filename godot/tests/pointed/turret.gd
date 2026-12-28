class_name RigTurret
extends SimulatedIdentity

# Test-only: a node code makes, with a field set to the marker under it (turret.tscn)

@export var spot: Marker3D
var seen := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	position.x += 0.0
	if spot != null:
		seen = spot.global_position
