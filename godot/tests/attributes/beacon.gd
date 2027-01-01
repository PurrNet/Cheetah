class_name MarkedBeacon
extends SimulatedIdentity

# Test-only: a node that MarkedWatch says who predicts

@export var side := 1.0
var age := 0


#@simulate
func _grow(_delta: float) -> void:
	age += 1
