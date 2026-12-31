## What a car and its wheels refuse, each with what to write
class_name Car
extends SimulatedVehicleBody3D

@onready var front_left: VehicleWheel3D = $FrontLeft
@export var other: Node3D
var speed := 0.0


func _ready() -> void:
	Simulated.on(early_spawned, _too_soon)
	Simulated.on(tick, _drive)


func _too_soon() -> void:
	front_left.wheel_radius = 0.3


func _drive(_delta: float) -> void:
	front_left.position = Vector3.ZERO
	front_left.global_position.y += 1.0
	front_left.rotate_x(0.1)
	front_left.visible = false
	front_left.add_child(null)
	front_left.use_as_traction = 3
	engine_force = "fast"
	front_left.is_in_contact(1)


func _process(_delta: float) -> void:
	speed = 1.0
	engine_force = 5.0
	front_left.brake = 1.0
	front_left.wheel_radius = 1.0
	front_left.position.y = 1.0
	front_left.visible = false
	other.visible = false
	other.global_position = Vector3.ZERO
	var shown := steering
	if front_left.is_in_contact() or front_left.get_rpm() > shown:
		print(brake)


@onready var fronts: Array[VehicleWheel3D] = [$FrontLeft, $FrontRight]


#@simulate
func _shifted(_delta: float) -> void:
	fronts[other_one()].position.y += further()


func other_one() -> int:
	speed += 1.0
	return int(speed) % 2


func further() -> float:
	speed += 1.0
	return speed
