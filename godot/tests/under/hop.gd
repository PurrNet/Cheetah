class_name RigHop
extends SimulatedIdentity

# Test-only: goes from the plain node it's under in the scene (rig.tscn) to a simulated one, and moves on on that

@export var to: RigCart
@export var keep := false
var ticks := 0
var at := Vector3.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 6 and to != null:
		reparent(to, keep)
	elif ticks <= 20:
		position += Vector3(0.1, 0, 0)
	at = position
