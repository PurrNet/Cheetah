class_name Maker2D
extends SimulatedIdentity2D

# Test-only: makes another puncher, turned

@export var puncher: PackedScene
var ticks := 0


#@simulate
func _make(_delta: float) -> void:
	ticks += 1
	if ticks == 5:
		var made := puncher.instantiate() as Puncher2D
		made.position = Vector2(600, 200)
		made.rotation = PI / 2
		add_sibling(made)
