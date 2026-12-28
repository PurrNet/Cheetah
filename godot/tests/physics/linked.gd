class_name Linked
extends SimulatedIdentity

# Test-only: nodes dragged into a script's slots in the Inspector. rig.tscn has two of these, each in the other's
# `other`, and both in the rack's `all`.

@export var other: Linked
@export var number := 0
var heard := 0


#@simulate
func _step(_delta: float) -> void:
	heard = 0
	if other != null:
		heard = other.number
