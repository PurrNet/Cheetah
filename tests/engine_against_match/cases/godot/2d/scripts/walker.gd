class_name Walker
extends SimulatedCharacterBody2D

# Godot's Basic Movement template, the keys pressed by the tick: `run` until `until`, and a jump at `jump`

@export var run := 0.0
@export var until := 100000
@export var jump := -1
@export var pulled := false   # by gravity on the floor too, as many a script has it
@export var glides := false   # keeps the speed it has while in the air
var ticks := 0
var floor := false
var wall := false
var ceiling := false


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if pulled or not is_on_floor():
		velocity += get_gravity() * delta
	if ticks == jump and is_on_floor():
		velocity.y = -400.0
	if not glides or is_on_floor() and ticks != jump:
		velocity.x = run if ticks <= until else 0.0
	move_and_slide()
	floor = is_on_floor()
	wall = is_on_wall()
	ceiling = is_on_ceiling()
