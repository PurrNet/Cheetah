## A simulated script that is a .purr component and more
class_name PlacedTank extends DuelPlayer

@export var fuel := 10


#@simulate
func _tick(_delta: float) -> void:
	fuel -= 1
	stats.armor += 0.5
