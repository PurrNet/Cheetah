class_name Steer
extends SimulatedInput

# Test-only: set once by the hot reload's test, which then puts another field before this one
var turn := 0.0
var nudge := 0 # Adds up, and each is in one tick, in this build and the next


func _init() -> void:
	Simulated.accumulate(nudge)
