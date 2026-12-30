class_name Feeler
extends SimulatedCharacterBody3D

# A walker that reads what its move met

@export var run := Vector3.ZERO
var only_floor := false
var only_wall := false
var up := Vector3.ZERO      # the floor's normal
var out := Vector3.ZERO     # the wall's
var real := Vector3.ZERO
var moved := Vector3.ZERO
var carried := Vector3.ZERO
var met := Vector3.ZERO     # the last thing's normal


#@simulate
func _step(delta: float) -> void:
	if not is_on_floor():
		velocity += get_gravity() * delta
	velocity.x = run.x
	velocity.z = run.z
	move_and_slide()
	only_floor = is_on_floor_only()
	only_wall = is_on_wall_only()
	up = get_floor_normal() if is_on_floor() else Vector3.ZERO
	out = get_wall_normal() if is_on_wall() else Vector3.ZERO
	real = get_real_velocity()
	moved = get_last_motion()
	carried = get_platform_velocity()
	met = Vector3.ZERO
	if get_slide_collision_count() > 0:
		met = get_slide_collision(get_slide_collision_count() - 1).get_normal()
