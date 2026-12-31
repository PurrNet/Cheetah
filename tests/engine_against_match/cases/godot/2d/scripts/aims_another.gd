class_name AimsAnother
extends SimulatedIdentity2D

# Has the node `on` holds look at a place that goes round it, and says its angle

@export var on: Node2D
var ticks := 0
var angle := 0.0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	on.look_at(on.global_position + Vector2(100, 0).rotated(ticks * 0.1))
	angle = on.rotation
