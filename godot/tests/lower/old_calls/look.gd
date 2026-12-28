class_name Look
extends SimulatedInput

var yaw := 0.0
var at := Vector3.ZERO
var jump := false
var steps := 0
var hand := TrackedTransform.new()


func _init() -> void:
	Simulated.absolute(at)
	Simulated.dont_extrapolate(jump)
	Simulated.accumulate(steps)
	Simulated.precision(hand, 0.01)
