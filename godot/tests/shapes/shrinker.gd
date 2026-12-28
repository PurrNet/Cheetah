class_name RigShrinker
extends SimulatedAnimatableBody3D

# Test-only: a plate that shrinks from under a ball, and with it every other of its Shape (rig.tscn)

@onready var plate: BoxShape3D = $Shape.shape
var wide := 0.0   # as simulated code reads it back
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks == 60 and delta > 0.0:
		plate.size = Vector3(1, plate.size.y, 1)
	wide = $Shape.shape.size.x
