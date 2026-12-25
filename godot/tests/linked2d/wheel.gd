class_name LinkedWheel
extends SimulatedRigidBody2D

# Test-only: LinkedCar's, a body under a body.

var at := Vector2.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	at = position
