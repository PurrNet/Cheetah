class_name Foo_bar
extends SimulatedIdentity

var hp := 3


# In the match this is `Foo_bar_x`, as `bar_x` of `Foo` is
func x() -> int:
	return hp + 1


func _ready() -> void:
	Simulated.on(tick, _tick)


func _tick(_delta: float) -> void:
	hp = x()
