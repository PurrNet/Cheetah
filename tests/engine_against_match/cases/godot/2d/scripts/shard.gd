class_name Shard
extends SimulatedIdentity2D

# A scene that another script makes. Its Splinter is under a plain node of the scene's, which is turned and larger

@export var splinter: Splinter


#@simulate
func _step(delta: float) -> void:
	position += Vector2(0, 60) * delta
