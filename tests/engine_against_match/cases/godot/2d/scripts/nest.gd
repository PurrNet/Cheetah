class_name Nest
extends SimulatedIdentity2D

# Turns a node its own scene has turned some rounds already, and says its angle

@export var inner: Node2D
var angle := 0.0


#@simulate
func _step(delta: float) -> void:
	angle = inner.rotation
	inner.rotation -= delta
