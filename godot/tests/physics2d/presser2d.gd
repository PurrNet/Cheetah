class_name Presser2D
extends SimulatedCharacterBody2D

# Test-only: walks one way for the whole of purr_godot_physics2d (rig2d.tscn), into what is there, already in something
# as it starts or with something pressed into it; twin2d.gd runs the same code on Godot's own move_and_slide.

@export var walk := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	if not is_on_floor():
		velocity.y += 980.0 * delta
	velocity.x = walk
	move_and_slide()
