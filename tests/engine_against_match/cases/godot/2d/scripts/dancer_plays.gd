class_name DancerPlays
extends SimulatedIdentity2D

# Plays its animator's state Second at the tick `at`

@export var at := 30
@onready var anim: PurrAnimator = $PurrAnimator
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == at:
		anim.play("Second")
