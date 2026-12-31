class_name Snare
extends SimulatedArea3D

# An area's `monitoring`: its own, another's, and those of all there are, read and set at once or once the tick is over

@export var other: Snare
var heard := 0


#@simulate
func _step(_delta: float) -> void:
	if monitoring and not other.monitoring:
		heard += 1
	monitoring = heard < 10
	set_deferred("monitoring", heard < 20)
	set_collision_mask_value(2, true)
	other.monitoring = not self.monitoring
	other.set_deferred("monitoring", false)
	for one: Snare in Simulated.find_all(Snare):
		if one.monitoring and one.heard > 30:
			one.monitoring = false
