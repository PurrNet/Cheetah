class_name RigHop2D
extends SimulatedIdentity2D

# Test-only: goes from the plain node it's under in the scene (rig2d.tscn) to a simulated one, and moves on on that

@export var to: RigCart2D
@export var keep := false
var ticks := 0
var at := Vector2.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 6 and to != null:
		reparent(to, keep)
	elif ticks <= 20:
		position += Vector2(1, 0)
	at = position
