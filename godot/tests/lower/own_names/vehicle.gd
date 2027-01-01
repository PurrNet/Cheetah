class_name Vehicle
extends SimulatedVehicleBody3D

var power := 1.0


#@simulate
func _step(_delta: float) -> void:
	var body := linear_velocity
	var vehicle := power
	engine_force = vehicle + body.length()
