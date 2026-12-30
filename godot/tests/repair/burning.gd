class_name RepairBurning
extends SimulatedComponent

# Test-only: hurts the node it's on for a while, then frees itself, as a child node of plain Godot does.

@export var lasts := 30
var ticks := 0


#@simulate
func _burn(_delta: float) -> void:
	ticks += 1
	var ogre := get_parent() as RepairOgre
	if ogre:
		ogre.health -= 1
	if ticks == lasts:
		queue_free()
