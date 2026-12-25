class_name Aim
extends SimulatedInput

signal fired

var yaw := 0.0
var words := ""
var path: Array[Vector3] = []
var _mine := 0.0


func clumsy() -> float:
	return $Nothing.x


func reaches() -> float:
	return Match.time


func _init() -> void:
	Simulated.absolute(yaw)
	Simulated.absolute(yaw)
	Simulated.dont_extrapolate(yaw)
	Simulated.absolute(_mine)
	Simulated.absolute(nothing)
	Simulated.absolute(yaw + 1.0)


func later() -> void:
	Simulated.dont_extrapolate(yaw)
	Simulated.dont_predict(yaw)
