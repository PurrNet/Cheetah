class_name SnapHelper
extends SimulatedIdentity

signal reset


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(reset, _reset)


func _step(_delta: float) -> void:
	move_home()


func move_home() -> void:
	Simulated.snap(self)


func _reset() -> void:
	Simulated.snap(self)
