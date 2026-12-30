class_name Bolt
extends SimulatedIdentity2D

# What a Maker makes, turned by the angle it was given

var heading := 0.0


#@simulate
func _step(_delta: float) -> void:
	heading = rotation
