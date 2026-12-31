class_name Bolt
extends SimulatedIdentity

# What a Maker makes, turned by the angles it was given

var heading := 0.0


#@simulate
func _step(_delta: float) -> void:
	heading = rotation.y
