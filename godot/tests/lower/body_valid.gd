class_name Dock
extends SimulatedArea3D

var valid_exits := 0
var invalid_exits := 0

#@on(body_exited)
func _exited(body: Node3D) -> void:
	if is_instance_valid(body):
		valid_exits += 1
	if not is_instance_valid(body):
		invalid_exits += 1
