class_name RigMaker2D
extends SimulatedIdentity2D

# Test-only: makes two strikers, one after the other (rig2d.tscn)

@export var striker: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 3 or ticks == 20:
		var made := striker.instantiate() as RigStriker2D
		made.position = Vector2(1000, ticks * 500)
		get_parent().add_child(made)
