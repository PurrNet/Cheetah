class_name DancerGoes
extends SimulatedIdentity2D

# Sets its animator's condition `go` from the tick `at` on

@export var at := 30
@onready var anim: PurrAnimator = $PurrAnimator
var go := false
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	go = ticks >= at
	anim.set_bool("go", go)
