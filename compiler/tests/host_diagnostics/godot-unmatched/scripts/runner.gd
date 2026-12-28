extends SimulatedCharacterBody3D
var speed := 1.0
#@simulate
func _run() -> void:
	velocity = Vector3(speed, 0, 0)
