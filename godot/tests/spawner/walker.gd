## A character the rig's first spawner makes
class_name RigWalker
extends SimulatedCharacterBody3D

@export var mark := 1
var steps := 0


#@simulate
func _step(_delta: float) -> void:
	steps += mark
