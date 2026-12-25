class_name RigShelf
extends SimulatedAnimatableBody3D

# Test-only: two boards, both of which let go of what's on them when their body leaves every layer (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 60:
		collision_layer = 0
		collision_mask = 0
