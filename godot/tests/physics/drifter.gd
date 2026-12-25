class_name Drifter
extends SimulatedCharacterBody3D

# Test-only: a character in Floating motion mode in purr_godot_physics (rig.tscn), along a slanted wall, over what would
# be a floor to a grounded one, and still against it once it goes at it squarely. play_physics.gd moves a CharacterBody3D
# of Godot's own in a room like it, by the same velocities, for the two to be compared.

var ticks := 0
var walls := 0
var floors := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 40:
		velocity = Vector3(6, 3, 1)
	elif ticks <= 65:
		velocity = Vector3(-2, -9, 2)
	else:
		velocity = Vector3(0.2, -6, 0)
	move_and_slide()
	if is_on_wall():
		walls += 1
	if is_on_floor() or is_on_ceiling():
		floors += 1
