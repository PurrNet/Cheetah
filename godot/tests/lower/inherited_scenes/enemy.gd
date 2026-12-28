class_name Enemy
extends SimulatedIdentity

@export var health := 3


#@simulate
func _grow(_delta: float) -> void:
	health += strength()


func strength() -> int:
	return 1
