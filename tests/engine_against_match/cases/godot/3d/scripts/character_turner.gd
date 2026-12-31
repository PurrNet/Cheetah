class_name CharacterBodyTurner
extends SimulatedCharacterBody3D

# Turns four ticks by its angles, then once more, and says them

@export var slides := false
var ticks := 0
var angles := Vector3.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 4:
		rotation.x += 1.0
	if ticks == 8:
		rotation.x += 0.25
	if slides and ticks < 10:
		move_and_slide()
	angles = rotation
