class_name BadPose
extends SimulatedIdentity

var tip := Vector3.ZERO
var _here := 0.0
var count := 0


func _ready() -> void:
	Simulated.rotation(tip)
	Simulated.position(_here)
	Simulated.position(count)
	Simulated.position(tip)
	Simulated.rotation(tip)
	Simulated.position(tip.x)
	if visible:
		Simulated.position(tip)
