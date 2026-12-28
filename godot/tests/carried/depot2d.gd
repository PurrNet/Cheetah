class_name RigDepot2D
extends SimulatedIdentity2D

# Test-only: stands aside, turned, adds a crib and a crate under itself and later moves off with what is there (rig2d.tscn)

@export var goods: Array[PackedScene]   # a crate, a crib and a tall one, twice as large
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks == 20:
		var made := goods[1].instantiate() as RigCrib2D
		made.position = Vector2(100, 0)
		made.number = 1
		add_child(made)
	if ticks == 22:
		var made := goods[0].instantiate() as RigCrib2D
		made.position = Vector2(700, 0)
		add_child(made)
	if ticks == 24:
		var made := goods[2].instantiate() as RigCrib2D
		made.position = Vector2(-600, 0)
		add_child(made)
	if ticks > 60:
		position += Vector2(0, 100) * delta
