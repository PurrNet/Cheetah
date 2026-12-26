class_name Troop
extends SimulatedIdentity
class Unit:
	var hp := 10
	var who := 0
var units: Array[Unit] = []
var chosen := 0
func _ready() -> void:
	Simulated.on(tick, _step)
func _step(_delta: float) -> void:
	if units.is_empty():
		units.append(Unit.new())
func hurt(at: int, by: int) -> void:
	units[at].hp -= by
