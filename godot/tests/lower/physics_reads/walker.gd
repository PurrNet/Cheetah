class_name Walker
extends SimulatedCharacterBody2D

var grounded := false

func _ready() -> void:
	Simulated.on(tick, _step)

func _step(_delta: float) -> void:
	move_and_slide()
	grounded = is_on_floor()

func _process(_delta: float) -> void:
	print(is_on_floor())
	print(self.velocity)
	print(grounded)
