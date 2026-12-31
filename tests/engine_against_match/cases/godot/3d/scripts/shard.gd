class_name Shard
extends SimulatedIdentity

# A scene that another script makes. Its Splinter is under a plain node of the scene's, which is turned and larger

@export var splinter: Splinter


#@simulate
func _step(delta: float) -> void:
	position += Vector3(0, 0, 1) * delta
