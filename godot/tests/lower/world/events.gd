extends SimulatedEvents

# The events autoload, Events: its signals are the whole match's. The rest of it is this machine's and isn't read.

signal round_over(winner: int, best: Scorer)
signal reset

var _shown := 0


func _process(_delta: float) -> void:
	_shown += 1
