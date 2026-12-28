## A car with a PurrCar under it, which its own code gives the pedals and reads
class_name Truck
extends SimulatedVehicleBody3D

@onready var car: PurrCar = $PurrCar
var fastest := 0.0


#@simulate
func _drive(_delta: float) -> void:
	car.throttle = Input.get_axis("ui_down", "ui_up")
	car.steer = Input.get_axis("ui_right", "ui_left")
	car.brake = 1.0 if Input.is_action_pressed("ui_accept") else 0.0
	car.handbrake = Input.is_action_pressed("ui_cancel")
	fastest = maxf(fastest, car.speed)
