class_name Truck
extends SimulatedVehicleBody3D


func _ready() -> void:
	Simulated.on(tick, _drive)


func _drive(_delta: float) -> void:
	$FrontLeft.brake = 1.0
