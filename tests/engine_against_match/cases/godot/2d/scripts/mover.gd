class_name Mover
extends SimulatedAnimatableBody2D

# A platform, a door, a pusher: goes `way` a second and turns `turn` radians a second, until `until`

@export var way := Vector2.ZERO
@export var turn := 0.0
@export var until := 100000   # ticks
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks > until:
		return
	if way != Vector2.ZERO:
		position += way * delta
	if turn != 0.0:   # Godot's Sync To Physics keeps the last one set in a tick alone
		rotation += turn * delta
