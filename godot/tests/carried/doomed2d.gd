class_name RigDoomed2D
extends SimulatedIdentity2D

# Test-only: stands still until it's freed, and what's under it (rig2d.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		queue_free()
