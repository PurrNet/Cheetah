class_name FoundItem
extends SimulatedIdentity

@export var damage := 1
var age := 0


#@simulate
func _grow(_delta: float) -> void:
	age += 1
