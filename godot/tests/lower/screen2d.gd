class_name Aimer2D
extends SimulatedIdentity2D

# A 2D node's: the place in the world under the pointer, through the 2D camera, and a fraction of the screen

var aim := Vector2.ZERO
var centre := Vector2.ZERO
var share := Vector2.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	aim = get_global_mouse_position()
	centre = get_viewport().get_camera_2d().get_screen_center_position()
	share = get_viewport().get_mouse_position() / get_viewport_rect().size
	rotation = (get_global_mouse_position() - position).angle()
