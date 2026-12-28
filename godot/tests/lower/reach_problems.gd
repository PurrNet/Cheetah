class_name ReachProblems
extends SimulatedIdentity

@onready var anim: PurrAnimator = $PurrAnimator


func _ready() -> void:
	Simulated.on(tick, _tick)


func _tick(_delta: float) -> void:
	anim.set_ik_position("Hand", 3.0)
	anim.set_ik_position(3, Vector3.ZERO)
	anim.set_ik_rotation("Hand", Vector3.ZERO)
	anim.set_ik_position_weight("Hand")
	anim.set_look_at_weight()
	anim.set_look_at_position(Vector3.ZERO, 1.0)
	anim.set_ik_position("Hand", global_position)
