## Another node of the match, which tells cars and their wheels what to do
class_name Marshal
extends SimulatedIdentity

@export var pace: Car
@export var parked: VehicleBody3D
var slowest := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	pace.engine_force = 200.0
	pace.steering -= 0.1
	pace.front_left.brake = pace.brake + 2.0
	pace.stop(pace.front_right)
	parked.brake = 10.0
	slowest = parked.engine_force
	for car in Simulated.find_all(Car):
		car.brake = 5.0
		slowest = minf(slowest, car.linear_velocity.length())
		if car.on is VehicleBody3D or car.on is VehicleWheel3D:
			(car.on as VehicleBody3D).engine_force = 1.0
