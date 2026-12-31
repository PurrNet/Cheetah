class_name TurnsAList
extends SimulatedIdentity

# Turns the nodes it put in lists, one of its own and one of a function's, and says their angles

@export var one: Node3D
@export var other: Node3D
@export var by := Vector3.ZERO
var held: Array[Node3D] = []
var angles := Vector3.ZERO
var other_angles := Vector3.ZERO


#@simulate
func _step(delta: float) -> void:
	if held.is_empty():
		held.append(one)
	for node in held:
		node.rotation += by * delta
		angles = node.rotation
	var these: Array[Node3D] = []
	these.push_back(other)
	these[0].rotation -= by * delta
	other_angles = these[0].rotation
