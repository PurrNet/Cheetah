class_name RigWalker
extends SimulatedCharacterBody3D

# Test-only: walks past what its reach, an area under it, meets (rig.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	velocity = Vector3(3, 0, 0)
	move_and_slide()
