class_name RigDucker
extends SimulatedCharacterBody3D

# Test-only: walks into a beam it can't walk under, and crouches by its one shape's height and place (rig.tscn)

var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks == 60:
		$Shape.shape.height *= 0.5
		$Shape.position.y -= 0.45
	velocity.y -= 9.8 * delta
	velocity.x = 3.0
	move_and_slide()
