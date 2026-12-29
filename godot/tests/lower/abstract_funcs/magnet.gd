class_name Magnet
extends SimulatedIdentity

@export var pulls: Pickup
var score := 0


#@simulate
func _pull(_delta: float) -> void:
	if pulls != null:
		score += pulls.points()
		pulls.take(2)
