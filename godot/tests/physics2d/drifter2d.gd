class_name Drifter2D
extends SimulatedCharacterBody2D

# Test-only: purr_godot_physics2d's character in Floating motion mode (rig2d.tscn), in a room of its own: along a wall it
# meets at a slant, into a corner, and at rest against a wall it meets squarely. twin2d.gd runs the same code on Godot's
# own move_and_slide, for the two to be compared.

var ticks := 0
var walls := 0
var floors := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 80:
		velocity = Vector2(120, 60)
	elif ticks <= 160:
		velocity = Vector2(-90, 150)
	elif ticks <= 240:
		velocity = Vector2(-200, -20)
	else:
		velocity = Vector2(60, -160)
	move_and_slide()
	if is_on_wall():
		walls += 1
	if is_on_floor() or is_on_ceiling():
		floors += 1
