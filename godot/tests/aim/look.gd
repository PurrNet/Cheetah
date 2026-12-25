class_name Look
extends SimulatedInput

# Test-only: the game's own input, set by each machine's script beside the camera's fields

var zoom := 1.5
var yaw := 0.0
var fire := false
# Avoid a script cycle. Aimer already references Look in its tick.
var at: SimulatedIdentity = null
var _sent := 0


func twice() -> float:
	return yaw * 2.0
