class_name Shepherds
extends SimulatedSystem


#@simulate
static func _all(own: NavigationAgent3D, _delta: float) -> void:
	own.target_position = Vector3.ZERO
