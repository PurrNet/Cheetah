class_name Prodder
extends SimulatedRigidBody2D

# Asks what it would meet, going along `motion`

@export var motion := Vector2.ZERO
var blocked := false
var room := 0.0
var met := Vector2.ZERO


#@simulate
func _look(_delta: float) -> void:
	blocked = test_move(global_transform, motion)
	room = motion.length()
	met = Vector2.ZERO
	var hit := move_and_collide(motion, true)
	if hit:
		room = hit.get_travel().length()
		met = hit.get_normal()
