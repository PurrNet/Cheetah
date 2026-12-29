## Another node drives a car it's given, and tunes it
class_name Valet
extends SimulatedIdentity

@export var car: PurrCar


#@simulate
func _step(_delta: float) -> void:
	car.top_speed = 5.0
	car.throttle = 0.5 if car.speed < 4.0 else 0.0
	for one: PurrCar in Simulated.find_all(PurrCar):
		one.downforce += 0.1
