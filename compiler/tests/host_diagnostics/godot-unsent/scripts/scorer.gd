class_name Scorer
extends SimulatedIdentity
var points := 0
func _ready() -> void:
	Simulated.on(Events.round_over, _on_round_over)
	Simulated.local(Events.scored, _heard)
func _heard(amount: int) -> void:
	print(amount)
func _on_round_over(winner: int) -> void:
	points = winner
