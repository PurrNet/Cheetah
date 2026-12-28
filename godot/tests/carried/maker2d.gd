class_name RigMaker2D
extends SimulatedIdentity2D

# Test-only: adds a crib beside itself, so under the depot it is under (rig2d.tscn)

@export var crib: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 25:
		var made := crib.instantiate() as RigCrib2D
		made.position = Vector2(200, 0)
		made.rotation = PI / 2
		made.number = 2
		add_sibling(made)
