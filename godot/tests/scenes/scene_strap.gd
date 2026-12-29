class_name SceneStrap
extends SimulatedIdentity

# Test-only: a part of pack.tscn: its strap, or its lid, which frees itself. Level 2 has one that does too (Cone).

@export var lid := false
var steps := 0


#@simulate
func _step(_delta: float) -> void:
	steps += 1
	if lid and steps == 5:
		queue_free()
