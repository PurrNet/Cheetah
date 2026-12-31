class_name Hopper
extends SimulatedIdentity

# Goes from what it's under in the scene to another node, and from there to a third

@export var first: SimulatedIdentity
@export var then: SimulatedIdentity
@export var keep := false
var at := Vector3.ZERO
var size := Vector3.ZERO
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
		position += Vector3(0.5, 0, 0) * delta
