class_name Ball
extends SimulatedCharacterBody2D

func _ready() -> void:
	Simulated.on(tick, _step)

func _step(delta: float) -> void:
	velocity.y -= 9.8 * delta
	move_and_slide()
