## Makes a car of car.tscn as the match runs, tells the plain VehicleBody3D what to do, and at last takes that one's
## wheel off and its own car away
class_name RigGarage
extends SimulatedIdentity

@export var car: PackedScene
@export var parked: VehicleBody3D
@export var parked_wheel: VehicleWheel3D
var ticks := 0
var parked_at := Vector3.ZERO     # its wheel's place, as simulated code reads it
var parked_steers := false
var parked_force := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 1:
		var made := car.instantiate() as RigCar
		made.position = Vector3(30, 1, 0)
		get_parent().add_child(made)
	if ticks == 60:
		parked.engine_force = -1000.0
		parked_wheel.steering = 0.5
	if parked_wheel != null:
		parked_at = parked_wheel.position
		parked_steers = parked_wheel.use_as_steering
		parked_force = parked.engine_force
	if ticks == 430:
		parked_wheel.queue_free()
		for c: RigCar in Simulated.find_all(RigCar):
			if c.position.x > 20.0:
				c.queue_free()
