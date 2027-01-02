class_name RigMaker
extends SimulatedIdentity

# Test-only: makes two strikers, one after the other (rig.tscn)

@export var striker: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 3 or ticks == 20:
		var made := striker.instantiate() as RigStriker
		made.position = Vector3(20, ticks * 10, 0)
		get_parent().add_child(made)
