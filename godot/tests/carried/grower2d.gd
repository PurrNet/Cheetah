class_name RigGrower2D
extends SimulatedIdentity2D

# Test-only: twice its size at once, with what's under it (rig2d.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		scale = Vector2(2, 2)
