class_name Rider2D
extends SimulatedCharacterBody2D

# Test-only: stands on a Cart2D in purr_godot_physics2d (rig2d.tscn) and jumps on it at `jump_at`; twin2d.gd runs the
# same code on Godot's own move_and_slide, for the two to be compared.

@export var jump_at := -1

var ticks := 0
var grounded_ticks := 0
var rising_ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	ticks += 1
	if not is_on_floor():
		velocity.y += 980.0 * delta
	else:
		velocity.x = 0.0
	if ticks == jump_at:
		velocity.y = -300.0
	move_and_slide()
	# Both riders have landed by tick 60. The lift reverses and the cart rider jumps at tick 150.
	if ticks >= 60 and ticks < 150:
		if is_on_floor():
			grounded_ticks += 1
		if absf(get_platform_velocity().y + 60.0) < 0.1:
			rising_ticks += 1
