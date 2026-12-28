class_name Scorer
extends SimulatedIdentity

# Emits the whole match's events and handles them: once for each Scorer, reading and writing its own fields

var points := 0
var rounds := 0
var last_winner := -1


#@simulate
func _step(_delta: float) -> void:
	points += 1
	if points >= 10:
		Events.round_over.emit(3, self)
		Events.reset.emit()


#@on(Events.round_over)
func _round_over(winner: int, best: Scorer) -> void:
	rounds += 1
	last_winner = winner
	if best != null:
		points = 0


#@on(Events.reset)
func _reset() -> void:
	points = 0
