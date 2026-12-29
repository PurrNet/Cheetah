class_name Seat
extends SimulatedIdentity

# What a whole match's handlers do to each node of their class: `player_left` checks the node's
# owner and sets its own field, `player_joined` reads other nodes and sets its own fields, a match-wide signal moves the
# node, and a child's handler reads and writes its parent's field. One that waits goes on as its node's.

var taken := false
var left := false
var free_seats := 0


#@simulate
func _step(_delta: float) -> void:
	if left:
		Events.reset.emit()


#@on(Simulated.player_joined)
func _on_joined(player: int) -> void:
	var count := 0
	for other: Seat in Simulated.find_all(Seat):
		if not other.taken:
			count += 1
	free_seats = count
	if player == owner_id:
		taken = true


#@on(Simulated.player_left)
func _on_left(player: int) -> void:
	await get_tree().create_timer(1.0).timeout
	if player == owner_id:
		left = true


#@on(Events.reset)
func _on_reset() -> void:
	position = Vector3(0, 1, 0)
	taken = false
