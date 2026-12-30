class_name RigHero
extends SimulatedCharacterBody3D

# Test-only: a character that goes on as the code that made it says (hero.tscn)

@export var kind := 0
var began := Vector3.ZERO


#@on(early_spawned)
func _begin() -> void:
	began = velocity


#@simulate
func _step(_delta: float) -> void:
	move_and_slide()
