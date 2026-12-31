class_name AsksPlaces
extends SimulatedIdentity

# Asks where any node is on what it's under, for which the match has where the plain nodes above others stand. No scene of the
# cases has it: each plays with it in the project as it does without it (hosts/godot.mjs, --beside)

@export var one: SimulatedIdentity
var at := Vector3.ZERO


#@simulate
func _asks(_delta: float) -> void:
	if one != null:
		at = one.position
