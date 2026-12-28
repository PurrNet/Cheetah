class_name SnapHelper
extends SimulatedIdentity

signal reset


#@simulate
func _step(_delta: float) -> void:
	move_home()


func move_home() -> void:
	Simulated.snap(self)


#@on(reset)
func _reset() -> void:
	Simulated.snap(self)
