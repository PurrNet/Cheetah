class_name Pointer
extends SimulatedIdentity

# What can't be asked of the camera in the match, each said with what to write (screen.md)

var at := Vector2.ZERO
var spot := Vector2.ZERO
var waited := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(Simulated.player_joined, _joined)
	Simulated.on(Simulated.player_left, _later)
	Simulated.command(aim).with_ownership()


func _step(_delta: float) -> void:
	at = get_viewport().get_mouse_position()
	var cam := get_viewport().get_camera_3d()
	spot = cam.unproject_position(position)
	var where := cam.global_position
	waited = where


func _joined(_player: int) -> void:
	spot = get_viewport().get_mouse_position() / get_viewport().get_visible_rect().size


func _later(_player: int) -> void:
	await get_tree().create_timer(1.0).timeout
	waited = get_viewport().get_camera_3d().project_ray_normal(Vector2(1.0, 2.0))


func aim(where: Vector3) -> void:
	waited = where + get_viewport().get_camera_3d().project_ray_normal(Vector2(0.0, 0.0))
