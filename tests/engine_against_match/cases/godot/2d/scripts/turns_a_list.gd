class_name TurnsAList
extends SimulatedIdentity2D

# Turns the nodes it put in lists, one of its own and one of a function's, and says their angle

@export var one: Node2D
@export var other: Node2D
@export var by := 0.0
var held: Array[Node2D] = []
var angle := 0.0
var other_angle := 0.0


#@simulate
func _step(delta: float) -> void:
	if held.is_empty():
		held.append(one)
	for node in held:
		node.rotation += by * delta
		angle = node.rotation
	var these: Array[Node2D] = []
	these.push_back(other)
	these[0].rotation -= by * delta
	other_angle = these[0].rotation
