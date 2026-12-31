class_name TurnsOthers
extends SimulatedIdentity2D

# Turns the node `on` holds by its angle, itself or through a function, and says it

@export var on: Node2D
@export var by := 0.0
@export var through := false
var angle := 0.0


#@simulate
func _step(delta: float) -> void:
	if through:
		angle = turned_by(on, by * delta)
	else:
		on.rotation += by * delta
		angle = on.rotation


func turned_by(node: Node2D, more: float) -> float:
	node.rotation += more
	return node.rotation
