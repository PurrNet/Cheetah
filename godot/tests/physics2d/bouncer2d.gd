class_name Bouncer2D
extends SimulatedCharacterBody2D

# Test-only: purr_godot_physics2d's character that goes by move_and_collide between two walls (rig2d.tscn); twin2d.gd
# runs the same code on Godot's own.

var speed := Vector2(240, 0)
var bounces := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var hit := move_and_collide(speed * delta)
	if hit and hit.get_collider() != null:
		bounces += 1
		speed = speed.bounce(hit.get_normal())
