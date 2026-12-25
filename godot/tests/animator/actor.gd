class_name PoseProbe
extends SimulatedIdentity

@onready var anim: PurrAnimator = $PurrAnimator
var playing := false


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	playing = anim.get_current_state_info(0).is_name("Reach")
