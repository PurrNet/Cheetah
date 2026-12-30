class_name Aimer
extends SimulatedIdentity

# Test-only: what its owner's camera says through its owner's pointer, each tick, kept in the match (screen.md): the
# ray as Godot casts it, a place 10 m along it, and where the pointer is as a fraction of the screen.

var ray_from := Vector3.ZERO
var ray_dir := Vector3.ZERO
var at_ten := Vector3.ZERO
var share := Vector2.ZERO
# ...and what its owner's machine set with Purr.set_input: Look's fields
var yaw := 0.0
var doubled := 0.0
var zoom := 0.0
var shots := 0
var was_fire := false
var marked: SimulatedIdentity
# ...its owner's presses, of T and of "fire" (the left mouse button and a pad's A too), and whether it's held
var keyed := 0
var fired := 0
var held := false
var was_keyed := false
# ...and the camera every input carries
var eye := Vector3.ZERO
var facing := Vector3.ZERO
var above := Vector3.ZERO
var lens := Vector2.ZERO # Its field of view and its shape
var planes := Vector2.ZERO


#@simulate
func _step(_delta: float, look: Look) -> void:
	yaw = look.yaw
	doubled = look.twice()
	zoom = look.zoom
	marked = look.at
	# A press is counted as it begins: the server holds the last input it has while the next is late,
	# as a slow machine's is
	if look.fire and not was_fire:
		shots += 1
	was_fire = look.fire
	var key := Input.is_physical_key_pressed(KEY_T)
	if key and not was_keyed:
		keyed += 1
	was_keyed = key
	if Input.is_action_just_pressed("fire"):
		fired += 1
	held = Input.is_action_pressed("fire")
	var seen := PlayerCamera.of(owner_id)
	eye = seen.position
	facing = seen.rotation * Vector3.FORWARD
	above = seen.rotation * Vector3.UP
	lens = Vector2(seen.fov, seen.aspect)
	planes = Vector2(seen.near, seen.far)
	var cam := get_viewport().get_camera_3d()
	var mouse := get_viewport().get_mouse_position()
	ray_from = cam.project_ray_origin(mouse)
	ray_dir = cam.project_ray_normal(mouse)
	at_ten = cam.project_position(mouse, 10.0)
	share = mouse / get_viewport().get_visible_rect().size
