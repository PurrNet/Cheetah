class_name Watcher
extends SimulatedIdentity

# Each player's camera as their input says, read with Godot's meanings (a camera looking along
# its -z, `size` the whole height), and the viewport camera's clip planes, field of view and size read of the camera
# every input carries, not sent again (screen.md)

var watching := 0
var eye := Vector3.ZERO
var forward := Vector3.ZERO
var half_height := 0.0
var reach := 0.0
var start := 0.0
var lens := 0.0
var tall := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	var cam := PlayerCamera.of(watching)
	eye = cam.position
	forward = cam.rotation * Vector3.FORWARD
	half_height = cam.size * 0.5 if cam.orthographic else cam.far * tan(deg_to_rad(cam.fov) * 0.5)
	var view := get_viewport().get_camera_3d()
	var near := view.near
	reach = view.far
	start = near
	lens = view.fov
	tall = view.size
