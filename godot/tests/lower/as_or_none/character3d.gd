class_name Character3D
extends SimulatedCharacterBody3D

# Named as a component of Purr's own, which each CharacterBody3D that moves has: this one is the game's

var stamina := 3


#@simulate
func _step(_delta: float) -> void:
	move_and_slide()
