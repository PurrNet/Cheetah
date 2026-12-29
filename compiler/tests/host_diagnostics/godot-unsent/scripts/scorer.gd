class_name Scorer
extends SimulatedIdentity
var points := 0
#@on(Events.scored) @local
func _heard(amount: int) -> void:
	print(amount)
#@on(Events.round_over)
func _on_round_over(winner: int) -> void:
	points = winner
