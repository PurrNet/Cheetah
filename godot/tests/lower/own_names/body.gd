class_name Body
extends SimulatedRigidBody3D

var hits := 0
var turned: Vector3


#@simulate
func _step(_delta: float) -> void:
	var body := 2.0
	linear_velocity = Vector3.UP * body
	halt(0.5)


func halt(body: float) -> void:
	linear_velocity *= body
	hits += 1
	turned = rotation
