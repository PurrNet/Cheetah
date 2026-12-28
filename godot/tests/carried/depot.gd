class_name RigDepot
extends SimulatedIdentity

# Test-only: stands aside, turned, adds a crib and a crate under itself and later moves off with what is there (rig.tscn)

@export var goods: Array[PackedScene]   # a crate, a crib and a tall one, twice as large
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks == 20:
		var made := goods[1].instantiate() as RigCrib
		made.position = Vector3(1, 0, 0)
		made.number = 1
		add_child(made)
	if ticks == 22:
		var made := goods[0].instantiate() as RigCrib
		made.position = Vector3(8, 0, 0)
		add_child(made)
	if ticks == 24:
		var made := goods[2].instantiate() as RigCrib
		made.position = Vector3(-6, 0, 0)
		add_child(made)
	if ticks > 60:
		position += Vector3(0, 0, 2) * delta
