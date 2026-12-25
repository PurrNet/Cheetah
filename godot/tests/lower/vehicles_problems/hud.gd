extends Node

@onready var car: Car = $Car
@onready var plain: VehicleBody3D = $Plain
var wheel: VehicleWheel3D


func _process(_delta: float) -> void:
	print(car.steering, car.front_left.get_skidinfo())
	print(plain.steering, wheel.get_rpm(), wheel.engine_force)
