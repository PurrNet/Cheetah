class_name Foo
extends SimulatedIdentity

var hp := 3


func bar_x() -> int:
	return hp


#@simulate
func _tick(_delta: float) -> void:
	hp = bar_x()
