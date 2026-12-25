class_name Door
extends SimulatedRigidBody2D

# Another 2D node's place, set: whole, one axis of it, and its turn

var other: Door


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	other.position = Vector2(1.0, 2.0)
	other.global_position += Vector2.RIGHT * delta
	other.position.y -= 3.0
	other.rotation = 0.5
	other.rotation += delta
