## Drives a plain VehicleBody3D by the PurrCar under it, and makes a truck of truck.tscn as the match runs
class_name RigValet
extends SimulatedIdentity

@export var truck: PackedScene
@export var parked: PurrCar
var ticks := 0
var seen := 0.0   # the plain car's speed, as this node reads it


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 1:
		var made := truck.instantiate() as RigTruck
		made.position = Vector3(60, 1, 0)
		get_parent().add_child(made)
	parked.throttle = 0.5
	parked.handbrake = ticks > 400
	seen = maxf(seen, parked.speed)
