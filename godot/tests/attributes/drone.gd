class_name MarkedDrone
extends SimulatedIdentity

# Test-only: a node that only the machine of the player it goes after predicts. Its `age` counts its ticks: on a client,
# one that is predicted is ahead of one that is as the server confirmed it

@export var seat := 0   # whom it goes after: the first who joins (the host), or the second
var joined := 0
var target := 0
var age := 0


#@should_predict
func _goes_after(player: int) -> bool:
	var after: Array[int] = []   # (its own, which it may change)
	after.append(target)
	return player in after


#@on(Simulated.player_joined)
func _pick(player: int) -> void:
	if joined == seat:
		target = player
	joined += 1


#@simulate
func _grow(_delta: float) -> void:
	age += 1
