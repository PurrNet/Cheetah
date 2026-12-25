## A car: what's said of all its wheels, of one, and what they say back
class_name Car
extends SimulatedVehicleBody3D

@export var power := 1500.0
@export var spare: VehicleWheel3D
@onready var front_left: VehicleWheel3D = $FrontLeft
@onready var front_right := %FrontRight as VehicleWheel3D
@onready var rear: Array[VehicleWheel3D] = [$RearLeft, get_node("Axle/../RearRight")]
@onready var _smoke: Node3D = $Smoke

var sliding := false
var turns := 0.0
var told := 0.0
var on: Node3D
var at := Vector3.ZERO


func _ready() -> void:
	Simulated.on(spawned, _set_up)
	Simulated.on(tick, _drive)
	Simulated.on(Simulated.player_left, _let_go)


func _set_up() -> void:
	mass = 900.0
	front_left.wheel_radius = 0.35
	front_right.suspension_stiffness *= 1.5
	for wheel in rear:
		wheel.use_as_traction = true


func _drive(_delta: float) -> void:
	var turn := Input.get_axis("ui_right", "ui_left")
	steering = move_toward(steering, turn * 0.4, 0.05)
	engine_force = power
	self.brake = 0.0
	engine_force *= 0.5
	front_left.brake = 3.0
	front_left.brake += 1.0
	rear[0].engine_force = front_left.engine_force + engine_force
	told = rear[0].steering
	sliding = not front_left.is_in_contact() or front_left.get_skidinfo() < 0.5
	turns = front_right.get_rpm()
	if front_left.is_in_contact():
		on = front_left.get_contact_body()
		at = front_left.get_contact_point() + front_left.get_contact_normal()
	at = front_left.global_position + front_left.position
	if front_left.get_parent() == self and front_left.wheel_friction_slip > 1.0 and front_left.use_as_steering:
		stop(front_left)
	apply_central_impulse(Vector3.UP * mass)


func stop(wheel: VehicleWheel3D) -> void:
	wheel.brake = 20.0
	brake = 1.0


func _let_go(_player: int) -> void:
	engine_force = 0.0
	front_left.engine_force = 5.0
