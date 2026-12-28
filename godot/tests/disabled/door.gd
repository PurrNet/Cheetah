class_name RigDoor
extends SimulatedIdentity

# Test-only: a door that nothing moves, with a StaticBody3D under it that goes off with it (rig.tscn)

var opened := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	opened += 0
