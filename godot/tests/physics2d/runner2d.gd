class_name Runner2D
extends SimulatedCharacterBody2D

# Test-only: purr_godot_physics2d's character (rig2d.tscn). It falls to the floor and runs right for a second, then
# stands; twin2d.gd runs the same code on Godot's own move_and_slide, for the two to be compared.

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	ticks += 1
	if not is_on_floor():
		velocity.y += 980.0 * delta
	if ticks <= 60:
		velocity.x = 100.0
	else:
		velocity.x = 0.0
	move_and_slide()
