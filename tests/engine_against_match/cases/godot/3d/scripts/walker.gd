class_name Walker
extends SimulatedCharacterBody3D

# Godot's Basic Movement template, the keys pressed by the clock: `run` until `until`, and a jump at `jump`

@export var run := Vector3.ZERO
@export var until := 1000.0
@export var jump := -1.0
var clock := 0.0
var jumped := false
var floor := false
var wall := false
var ceiling := false


#@simulate
func _step(delta: float) -> void:
	clock += delta
	if not is_on_floor():
		velocity += get_gravity() * delta
	if jump >= 0.0 and clock > jump and is_on_floor() and not jumped:
		jumped = true
		velocity.y = 4.5
	var way := run if clock < until else Vector3.ZERO
	velocity.x = way.x
	velocity.z = way.z
	move_and_slide()
	floor = is_on_floor()
	wall = is_on_wall()
	ceiling = is_on_ceiling()
