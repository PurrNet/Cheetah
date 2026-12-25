class_name Turret
extends SimulatedIdentity

# What the code asks of the camera and the screen of the player who owns the node (screen.md): each a field of the
# player's input, worked out on that player's machine by the runner's sampler (screen.sampler)

var facing := Vector3.ZERO
var target := Vector3.ZERO
var across := 0.0
var above := 0
var high := 0.0
var behind := false


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	var mouse := get_viewport().get_mouse_position()
	var cam := get_viewport().get_camera_3d()
	var from := cam.project_ray_origin(mouse)
	facing = cam.project_ray_normal(mouse)
	target = from + facing * 10.0
	target = cam.project_position(mouse, 10.0)
	across = mouse.x / get_viewport().get_visible_rect().size.x
	if cam.project_position(mouse, 10.0).y > 0.0:
		above += 1
	behind = cam.is_position_behind(Vector3(0.0, 0.0, 5.0))
	lift()


func lift() -> void:
	high = get_viewport().get_camera_3d().project_ray_origin(get_viewport().get_mouse_position()).y
