class_name Walker
extends SimulatedCharacterBody3D

@onready var anim: PurrAnimator = $PurrAnimator

var tired := 0.0


func _ready() -> void:
	Simulated.on(tick, _rest)


func _rest(delta: float) -> void:
	tired -= delta


func walk() -> bool:
	velocity.x = 4.0
	return move_and_slide()


func show_speed() -> void:
	anim.set_float("Speed", velocity.x)
