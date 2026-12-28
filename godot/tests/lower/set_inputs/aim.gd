class_name Aim
extends SimulatedInput

const REACH := 12.0

#@absolute
var yaw := 0.0
var fire := false


# One of an input's functions may take another
func toward(move: Move) -> float:
	return yaw + move.along(REACH).x
