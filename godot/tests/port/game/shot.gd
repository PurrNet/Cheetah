class_name Shot
extends Node3D

var _age = 0.0


func _process(delta):
	position.z -= 10.0 * delta
	_age += delta
	if _age > 1.0:
		queue_free()
