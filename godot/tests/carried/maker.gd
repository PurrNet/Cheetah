class_name RigMaker
extends SimulatedIdentity

# Test-only: adds a crib beside itself, so under the depot it is under (rig.tscn)

@export var crib: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 25:
		var made := crib.instantiate() as RigCrib
		made.position = Vector3(2, 0, 0)
		made.rotation = Vector3(0, PI / 2, 0)
		made.number = 2
		add_sibling(made)
