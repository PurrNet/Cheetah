class_name Player
extends SimulatedIdentity

# A game with several inputs, each set on its own: a function takes those it wants, in any order

signal hurt(amount: int)

var heading := 0.0
var shots := 0
var target := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _walk)
	Simulated.on(tick, _shoot)
	Simulated.on(tick, _look)
	Simulated.on(hurt, _hurt)


func _walk(delta: float, move: Move) -> void:
	position += move.along(4.0) * delta


func _shoot(aim: Aim, delta: float, move: Move) -> void:
	heading = aim.toward(move)
	lean(move, aim, delta)
	if aim.fire and not move.jump:
		shots += 1


# The camera's fields are in an input of their own
func _look(_delta: float, aim: Aim) -> void:
	target = get_viewport().get_camera_3d().project_position(get_viewport().get_mouse_position(), 5.0)
	seen(aim)


func _hurt(amount: int, aim: Aim) -> void:
	shots -= amount + int(aim.yaw)


func lean(move: Move, aim: Aim, delta: float) -> void:
	position.y += move.direction.x * aim.yaw * delta


func seen(aim: Aim) -> void:
	target += get_viewport().get_camera_3d().project_position(get_viewport().get_mouse_position(), 10.0) * aim.yaw
