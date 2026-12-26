class_name RigPrize
extends SimulatedRigidBody3D

# Test-only: a body with no weight, for a reach to meet (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
