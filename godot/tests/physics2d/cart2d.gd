class_name Cart2D
extends SimulatedAnimatableBody2D

# Test-only: what purr_godot_physics2d's riders stand on (rig2d.tscn). It goes at `speed`, and back from `back_at`.

@export var speed := Vector2(60, 0)
@export var back_at := 1000

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	ticks += 1
	if ticks < back_at:
		position += speed * delta
	else:
		position -= speed * delta
