## The rig's car with a PurrCar under it (truck.tscn): away, a turn to the right, the brakes, and then backwards
class_name RigTruck
extends SimulatedVehicleBody3D

@onready var car: PurrCar = $PurrCar
var ticks := 0
var fastest := 0.0
var stood := false   # the brakes had it standing
var backwards := 0.0


#@simulate
func _drive(_delta: float) -> void:
	ticks += 1
	car.throttle = 1.0 if ticks > 30 and ticks <= 420 else -1.0 if ticks > 540 else 0.0
	car.steer = 1.0 if ticks > 300 and ticks <= 420 else 0.0
	car.brake = 1.0 if ticks > 420 and ticks <= 540 else 0.0
	fastest = maxf(fastest, car.speed)
	backwards = minf(backwards, car.speed)
	if ticks == 540:
		stood = absf(car.speed) < 0.1
