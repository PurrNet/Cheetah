class_name Troop
extends SimulatedIdentity
class Unit:
	var hp := 10
	var who := 0
var units: Array[Unit] = []
var chosen := 0
#@simulate
func _step(_delta: float) -> void:
	if units.is_empty():
		units.append(Unit.new())
func hurt(at: int, by: int) -> void:
	units[at].hp -= by
