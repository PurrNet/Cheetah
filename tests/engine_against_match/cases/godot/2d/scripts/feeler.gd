class_name Feeler
extends SimulatedCharacterBody2D

# A walker that reads what its move met

@export var run := 0.0
var only_floor := false
var only_wall := false
var up := Vector2.ZERO      # the floor's normal
var out := Vector2.ZERO     # the wall's
var real := Vector2.ZERO
var moved := Vector2.ZERO
var carried := Vector2.ZERO
var met := Vector2.ZERO     # the last thing's normal


#@simulate
func _step(delta: float) -> void:
	if not is_on_floor():
		velocity += get_gravity() * delta
	velocity.x = run
	move_and_slide()
	only_floor = is_on_floor_only()
	only_wall = is_on_wall_only()
	up = get_floor_normal() if is_on_floor() else Vector2.ZERO
	out = get_wall_normal() if is_on_wall() else Vector2.ZERO
	real = get_real_velocity()
	moved = get_last_motion()
	carried = get_platform_velocity()
	met = Vector2.ZERO
	if get_slide_collision_count() > 0:
		met = get_slide_collision(get_slide_collision_count() - 1).get_normal()
