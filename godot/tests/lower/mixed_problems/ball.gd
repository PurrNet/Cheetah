class_name Ball2D
extends SimulatedRigidBody2D

# A game with a 2D body (this) and a 3D one (cube.gd): the match's 2D and 3D worlds never meet, so it has one or the other


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	rotation += 0.1
