class_name DancerSpeeds
extends SimulatedIdentity2D

# Raises its animator's `speed` by `rate` a second

@export var rate := 1.0
@onready var anim: PurrAnimator = $PurrAnimator
var speed := 0.0


#@simulate
func _step(delta: float) -> void:
	speed += rate * delta
	anim.set_float("speed", speed)
