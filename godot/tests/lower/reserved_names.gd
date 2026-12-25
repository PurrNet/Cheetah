class_name ViewTime
extends SimulatedIdentity
signal purr_fail(purr_system: int)
var purr_data := 1

func _ready() -> void:
	Simulated.on(tick, _step)

func _step(_delta: float) -> void:
	var purr_time := 2147483648
	var purr_count := 2
	for purr_i in range(3):
		purr_data += purr_i + purr_count
