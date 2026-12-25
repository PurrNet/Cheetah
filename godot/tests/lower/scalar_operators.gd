class_name Component
extends SimulatedIdentity

var value := 0.0
var index := -2147483648

func _ready() -> void:
	Simulated.on(tick, _step)

func _step(_delta: float) -> void:
	var root := sqrt(index)
	var top := max(index, value)
	value = +value + root + top
	value = - -value
	value = min(value, 2.0, 3.0)
	value = max(0.0, value, 1.0, 2.0)
	value = min(value)
