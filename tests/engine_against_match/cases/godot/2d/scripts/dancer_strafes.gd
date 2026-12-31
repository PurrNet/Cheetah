class_name DancerStrafes
extends SimulatedIdentity2D

# Raises its animator's `speed` by `rate` a second, and lowers its `side` as much from 1

@export var rate := 1.0
@onready var anim: PurrAnimator = $PurrAnimator
var speed := 0.0
var side := 1.0


#@simulate
func _step(delta: float) -> void:
	speed += rate * delta
	side -= rate * delta * 0.5
	anim.set_float("speed", speed)
	anim.set_float("side", side)
