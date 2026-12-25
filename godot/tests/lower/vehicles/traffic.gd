## A system over every car
class_name Traffic
extends SimulatedSystem


static func _ready() -> void:
	Simulated.on(Simulated.tick, _coast)
	Simulated.on(Simulated.tick, _rain)
	Simulated.on(Simulated.tick, _count)


static func _coast(body: SimulatedVehicleBody3D, delta: float) -> void:
	body.engine_force -= 10.0 * delta
	body.apply_central_force(Vector3.DOWN * body.mass)


static func _rain(car: Car) -> void:
	car.brake = car.engine_force * 0.01
	car.front_left.wheel_friction_slip = 2.0
	car.front_left.steering = 0.1


static func _count(car: VehicleBody3D) -> void:
	car.linear_velocity *= 0.99
