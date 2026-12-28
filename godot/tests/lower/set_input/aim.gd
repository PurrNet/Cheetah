class_name Aim
extends SimulatedInput

enum Stance { STAND, CROUCH }

const REACH := 12.0

@export var yaw := 0.0
var pitch: float
var move := Vector2.ZERO
var zoom := 1.5
var fire := false
var slot := 2
var stance := Stance.STAND
var target: Player = null
var recoil := Vector2.ZERO
var steps := 0
var reload := false
var pushed: Vector3
var _speed := 0.003


# A function of the fields, which simulated code may call
func wish(speed: float) -> Vector3:
	return ahead() * move.y * speed


func ahead() -> Vector3:
	return Vector3(-sin(yaw), 0.0, -cos(yaw))


func crouched() -> bool:
	return stance == Stance.CROUCH


# Plain code's own: the match never calls it, so it may be any GDScript
func turn(event: InputEventMouseMotion) -> void:
	yaw -= event.relative.x * _speed
	$Nothing.call_deferred(&"x")


func _init() -> void:
	Simulated.absolute(target)
	Simulated.dont_extrapolate(fire)
	Simulated.accumulate(recoil)
	Simulated.accumulate(steps)
	Simulated.accumulate(reload)
	Simulated.accumulate(pushed)
