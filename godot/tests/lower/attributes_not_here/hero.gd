class_name Hero
extends SimulatedIdentity
signal damaged(amount: int)
var hp := 3
#@simulate
func _step(_delta: float, input: Look) -> void:
	hp = int(input.yaw)
