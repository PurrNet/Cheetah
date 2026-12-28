class_name Foo
extends SimulatedIdentity

var hp := 3


func bar_x() -> int:
	return hp


func _ready() -> void:
	Simulated.on(tick, _tick)


func _tick(_delta: float) -> void:
	hp = bar_x()
