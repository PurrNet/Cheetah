class_name Barrel
extends SimulatedRigidBody2D

# A body whose shape isn't about its middle, which pushes itself once, at a point

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 5:
		apply_impulse(Vector2(0, 90), Vector2(60, 0))
