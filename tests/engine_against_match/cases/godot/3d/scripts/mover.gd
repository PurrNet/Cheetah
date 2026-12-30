class_name Mover
extends SimulatedAnimatableBody3D

# A platform, a door, a pusher: goes `way` a second and turns `turn` radians a second, until `until`

@export var way := Vector3.ZERO
@export var turn := Vector3.ZERO
@export var until := 100000   # ticks
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks > until:
		return
	if way != Vector3.ZERO:
		position += way * delta
	if turn != Vector3.ZERO:   # Godot's Sync To Physics keeps the last one set in a tick alone
		rotation += turn * delta
