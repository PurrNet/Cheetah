class_name RigPivot
extends SimulatedIdentity

# Test-only: turns a quarter at once, with what's under it (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		rotation.y = PI / 2
