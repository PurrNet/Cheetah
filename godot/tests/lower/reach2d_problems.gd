class_name ReachFlat
extends SimulatedIdentity2D

@onready var anim: PurrAnimator = $PurrAnimator


#@simulate
func _tick(_delta: float) -> void:
	anim.set_ik_position("Hand", Vector3.ZERO)
