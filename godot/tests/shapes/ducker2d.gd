class_name RigDucker2D
extends SimulatedCharacterBody2D

# Test-only: walks into a beam it can't walk under, and crouches by its one shape's size and place (rig2d.tscn)

var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks == 60:
		$Shape.shape.size = Vector2(20, 20)
		$Shape.position.y = 20.0
	velocity.y += 980.0 * delta
	velocity.x = 150.0
	move_and_slide()
