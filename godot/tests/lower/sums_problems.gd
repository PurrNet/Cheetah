class_name Muddler
extends SimulatedIdentity

var aim := 0.0
var solid := Vector3(1, 2, 3)


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	aim = wrapf(aim, 1.0)
	solid = solid.rotated(1.0)
	solid = solid.limit_length(1.0, 2.0)
	aim = solid.angle()
