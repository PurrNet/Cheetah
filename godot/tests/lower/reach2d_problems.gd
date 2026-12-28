class_name ReachFlat
extends SimulatedIdentity2D

@onready var anim: PurrAnimator = $PurrAnimator


func _ready() -> void:
	Simulated.on(tick, _tick)


func _tick(_delta: float) -> void:
	anim.set_ik_position("Hand", Vector3.ZERO)
