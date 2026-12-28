class_name Look
extends SimulatedInput
var yaw := 0.0
#@position
var at := Vector3.ZERO
#@simulate
func turned() -> float:
	return yaw
