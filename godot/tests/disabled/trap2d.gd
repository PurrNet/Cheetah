class_name RigTrap2D
extends SimulatedArea2D

# Test-only: an area that counts what comes and goes, whose `monitoring` the switch sets, or its own code (rig2d.tscn)

@export var itself := false
var ticks := 0
var came := 0
var went := 0
var heard := 0   # The ticks it began with its `monitoring` on


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if monitoring:
		heard += 1
	if itself and ticks == 30:
		monitoring = false
	if itself and ticks == 60:
		self.monitoring = not monitoring
	if itself and ticks == 90:
		set_deferred("monitoring", false)


#@on(body_entered)
func _came(_body: Node2D) -> void:
	came += 1


#@on(body_exited)
func _went(_body: Node2D) -> void:
	went += 1
