class_name Walker
extends SimulatedCharacterBody3D

# Godot's Basic Movement template, the keys pressed by the tick: `run` until `until`, and a jump at `jump`

@export var run := Vector3.ZERO
@export var until := 100000
@export var jump := -1
@export var falls := true
@export var pulled := false   # by gravity on the floor too, as many a script has it
@export var glides := false   # keeps the speed it has while in the air
var ticks := 0
var floor := false
var wall := false
var ceiling := false


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if falls and (pulled or not is_on_floor()):
		velocity += get_gravity() * delta
	if ticks == jump and is_on_floor():
		velocity.y = 4.5
	var way := run if ticks <= until else Vector3.ZERO
	if not glides or is_on_floor() and ticks != jump:
		velocity.x = way.x
		velocity.z = way.z
	if not falls:
		velocity.y = way.y
	move_and_slide()
	floor = is_on_floor()
	wall = is_on_wall()
	ceiling = is_on_ceiling()
