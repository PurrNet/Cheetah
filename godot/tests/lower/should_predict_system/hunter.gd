class_name Hunter
extends SimulatedIdentity

@export var tracker: Tracker
var hp := 10
var reach := 1.0
var leads := false


#@simulate
func _find(_delta: float) -> void:
	tracker.target = owner_id
