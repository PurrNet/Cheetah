class_name RigHero2D
extends SimulatedCharacterBody2D

# Test-only: a character that goes on as the code that made it says (hero2d.tscn)

@export var kind := 0
var began := Vector2.ZERO


#@on(early_spawned)
func _begin() -> void:
	began = velocity


#@simulate
func _step(_delta: float) -> void:
	move_and_slide()
