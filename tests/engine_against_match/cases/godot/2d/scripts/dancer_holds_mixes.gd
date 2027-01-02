class_name DancerHoldsMixes
extends DancerHolds

# ...and mixes its animator's clips by `speed`, which goes up by `rate` a second to 1

@export var rate := 0.26
@onready var anim: PurrAnimator = $PurrAnimator
var speed := 0.0


#@simulate
func _step(delta: float) -> void:
	speed = minf(speed + rate * delta, 1.0)
	anim.set_float("speed", speed)
