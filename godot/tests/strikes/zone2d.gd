class_name RigZone2D
extends SimulatedArea2D

# Test-only: counts what comes into it, as its striker's animations have it on and off (rig2d.tscn)

var came := 0


#@on(body_entered)
func _came(_body: Node2D) -> void:
	came += 1
