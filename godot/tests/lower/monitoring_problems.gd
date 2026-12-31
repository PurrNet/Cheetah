class_name Snare
extends SimulatedArea2D

@export var other: Snare
var heard := 0


#@simulate
func _step(_delta: float) -> void:
	monitoring = heard
	other.monitoring = "off"
	other.set_deferred("monitoring", 0)
