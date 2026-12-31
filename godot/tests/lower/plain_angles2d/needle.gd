class_name Needle
extends SimulatedIdentity2D

# Dial in 2D, whose angle is a number

@export var other: Needle
var seen := 0.0
var asked := 0


func which() -> Needle:
	asked += 1
	return other


#@simulate
func _own(delta: float) -> void:
	rotation += delta
	rotation_degrees = seen
	rotation_degrees -= 360.0
	seen = rotation + rotation_degrees
	rotate(delta)
	look_at(Vector2(100, 0))


#@simulate
func _others(delta: float) -> void:
	if other == null:
		return
	other.rotation = seen
	other.rotation_degrees += seen
	which().rotation *= 2.0
	other.rotate(delta)
	other.look_at(Vector2(100, 0))
	seen = other.rotation
	seen = which().rotation_degrees
