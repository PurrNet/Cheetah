extends SimulatedEvents
signal round_over(winner: int)
#@on(round_over) @local
func _over(_winner: int) -> void:
	pass
