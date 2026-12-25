class_name Lamp
extends SimulatedRigidBody3D

@onready var anim: PurrAnimator = $PurrAnimator
var other: Lamp

func _ready() -> void:
	Simulated.on(tick, _look)

func _look(_delta: float) -> void:
	if other.on_two():
		other.wave()
		other.hide_from_two()

func on_two() -> bool:
	return get_collision_layer_value(2) or collision_mask == 3

func hide_from_two() -> void:
	set_collision_layer_value(2, false)

func wave() -> void:
	anim.set_trigger("Wave")

func waving() -> bool:
	return anim.is_in_transition()

func both() -> bool:
	return other.waving()
