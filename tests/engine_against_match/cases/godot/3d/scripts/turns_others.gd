class_name TurnsOthers
extends SimulatedIdentity

# Turns the node `on` holds by its angles, itself or through a function, and says them

@export var on: Node3D
@export var by := Vector3.ZERO
@export var through := false
var angles := Vector3.ZERO


#@simulate
func _step(delta: float) -> void:
	if through:
		angles = turned_by(on, by * delta)
	else:
		on.rotation += by * delta
		angles = on.rotation


func turned_by(node: Node3D, more: Vector3) -> Vector3:
	node.rotation.x += more.x
	node.rotation.y += more.y
	return node.rotation
