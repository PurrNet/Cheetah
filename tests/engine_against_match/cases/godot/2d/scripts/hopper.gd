class_name Hopper
extends SimulatedIdentity2D

# Goes from what it's under in the scene to another node, and from there to a third

@export var first: SimulatedIdentity2D
@export var then: SimulatedIdentity2D
@export var keep := false
var at := Vector2.ZERO
var size := Vector2.ZERO
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	at = position
	size = scale
	if ticks == 6:
		reparent(first, keep)
	elif ticks == 20:
		reparent(then, keep)
	else:
		position += Vector2(30, 0) * delta
