class_name DancerHoldsGoes
extends DancerHolds

# ...and goes to its animator's second state at the tick `at`, and back at `back`

@export var at := 50
@export var back := 110
@onready var anim: PurrAnimator = $PurrAnimator
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	anim.set_bool("go", ticks >= at and ticks < back)
	anim.set_bool("stay", ticks >= back)
