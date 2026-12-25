## The rig's car (rig.tscn, car.tscn): off after a second, a turn to the left, then the brakes. vehicles_twin.gd calls
## _set_up and _drive on Godot's own VehicleBody3D, which this script is as well.
class_name RigCar
extends SimulatedVehicleBody3D

@onready var front_left: VehicleWheel3D = $FrontLeft
@onready var rear: Array[VehicleWheel3D] = [$RearLeft, $"RearRight"]
@export var front_right: VehicleWheel3D
var ticks := 0
var wheels := 0        # what `spawned` found
var grip := 1.0        # the least of the front left's
var rolls := 0.0       # the most a rear wheel turned, in rpm
var landed := 0        # the tick all four stood on the road
var let_go := false    # the made car's wheels meet nothing once its mask has nothing in it
var on_road := false   # and that get_contact_body gave a body that isn't a car


func _ready() -> void:
	Simulated.on(spawned, _set_up)
	Simulated.on(tick, _drive)


func _set_up() -> void:
	wheels = rear.size() + (1 if front_left.wheel_radius > 0.0 else 0) + (1 if front_right.wheel_radius > 0.0 else 0)
	front_left.wheel_friction_slip = 3.0
	front_right.wheel_friction_slip = 3.0
	for wheel in rear:
		wheel.wheel_friction_slip = 3.0


func _drive(_delta: float) -> void:
	ticks += 1
	engine_force = 1500.0 if ticks > 60 and ticks <= 240 else 0.0
	steering = move_toward(steering, 0.3 if ticks > 150 and ticks <= 300 else 0.0, 0.02)
	brake = 15.0 if ticks > 330 else 0.0
	if ticks == 270:
		front_right.brake = 1.0
	if landed == 0 and front_left.is_in_contact() and front_right.is_in_contact() and rear[0].is_in_contact() and rear[1].is_in_contact():
		landed = ticks
		var road := rear[0].get_contact_body()
		on_road = road != null and not road is VehicleBody3D
	if landed > 0:
		grip = minf(grip, front_left.get_skidinfo())
	if position.x > 20.0 and ticks == 424:
		collision_mask = 0
	if ticks == 426:
		let_go = not (front_left.is_in_contact() or rear[1].is_in_contact())
	rolls = maxf(rolls, absf(rear[1].get_rpm()))
