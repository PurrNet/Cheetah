class_name RigZone
extends SimulatedArea3D

# Test-only: counts what comes into it, as its striker's animations have it on and off (rig.tscn)

var came := 0


#@on(body_entered)
func _came(_body: Node3D) -> void:
	came += 1
