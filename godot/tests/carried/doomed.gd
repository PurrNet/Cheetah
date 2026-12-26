class_name RigDoomed
extends SimulatedIdentity

# Test-only: stands still until it's freed, and what's under it (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		queue_free()
