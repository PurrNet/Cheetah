class_name Slipper2D
extends SimulatedRigidBody2D

# Test-only: a box held against a wall of tiles as it falls, in purr_godot_physics2d (rig2d.tscn); twin2d.gd runs the
# same code on Godot's own physics.


#@simulate
func _step(_delta: float) -> void:
	linear_velocity = Vector2(120.0, linear_velocity.y)
