class_name CharacterBodyTurner
extends SimulatedCharacterBody2D

# Turns four ticks by its angle, then once more, and says it

@export var slides := false
var ticks := 0
var angle := 0.0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 4:
		rotation += 1.0
	if ticks == 8:
		rotation += 0.25
	if slides and ticks < 10:
		move_and_slide()
	angle = rotation
