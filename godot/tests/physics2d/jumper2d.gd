class_name Jumper2D
extends SimulatedCharacterBody2D

# Test-only: purr_godot_physics2d's second character (rig2d.tscn). It runs right through the side of a one-way Gate,
# stands under a one-way Ledge, jumps up through it and lands on it; twin2d.gd runs the same code on Godot's own
# move_and_slide, for the two to be compared.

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
	if ticks == 90:
		velocity.y = -560.0
	move_and_slide()
