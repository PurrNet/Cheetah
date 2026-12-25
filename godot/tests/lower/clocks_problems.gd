class_name ClocksProblems
extends SimulatedIdentity

var age := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	Match.time = 1.0
	age += Match.nope
	Match.time_since_level_load = 2.0
