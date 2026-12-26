class_name RigGrower
extends SimulatedIdentity

# Test-only: twice its size at once, with what's under it (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		scale = Vector3(2, 2, 2)
