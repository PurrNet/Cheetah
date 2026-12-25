class_name Turret
extends SimulatedIdentity

# The game's own input, and the camera's fields in it

var target := Vector3.ZERO
var shots := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float, aim: Aim) -> void:
	look()
	if aim.fire:
		shots += 1


func look() -> void:
	target = get_viewport().get_camera_3d().project_position(get_viewport().get_mouse_position(), 10.0)
