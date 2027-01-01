class_name FoundNodeProblems
extends SimulatedIdentity

@export var other: FoundNodeProblems
var which := "Door"


#@simulate
func _step(_delta: float) -> void:
	get_node(which).position = Vector3.ZERO
	other.get_node("Door").position = Vector3.ZERO
	get_node("/root/Main/Door").position = Vector3.ZERO
	get_tree().current_scene.get_node(which).position = Vector3.ZERO
