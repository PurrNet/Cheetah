class_name SlowedMoves
extends SimulatedCharacterBody2D

# move_and_collide in a match whose code slows it, alone, after move_and_slide and before it, run by
# compiler/tests/e2e/godot_slowed_moves.purr

var how := 0


#@command @sender
func slow(_sender: int, value: float) -> void:
	Match.time_scale = value


#@simulate
func _step(delta: float) -> void:
	velocity = Vector2(0.0, 60.0)
	if how == 2:
		move_and_slide()
	move_and_collide(Vector2(120.0, 0.0) * delta)
	if how == 1:
		move_and_slide()
