class_name Pad
extends SimulatedArea2D

# others_bodies3d.gd's in 2D


#@on(body_entered)
func _entered(body: Node2D) -> void:
	if body is RigidBody2D:
		(body as RigidBody2D).linear_velocity = Vector2.UP * 500.0
		(body as RigidBody2D).angular_velocity = 0.0
	elif body is CharacterBody2D:
		(body as CharacterBody2D).velocity.y = -300.0
