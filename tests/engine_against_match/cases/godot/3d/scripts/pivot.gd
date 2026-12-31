class_name Pivot
extends SimulatedIdentity

# A node with no body, that goes, turns and grows as its script says

@export var way := Vector3.ZERO
@export var turn := Vector3.ZERO
@export var grow := Vector3.ZERO
@export var until := 100000   # ticks
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks > until:
		return
	position += way * delta
	rotation += turn * delta
	scale += grow * delta
