class_name RigShard
extends SimulatedIdentity

# Test-only: make.gd makes it beside itself, on the plain node that is under (rig.tscn)

var ticks := 0
var at := Vector3.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 10:
		position += Vector3(0, 0, 0.1)
	at = position
