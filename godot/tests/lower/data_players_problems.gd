class_name Board
extends SimulatedIdentity

# Nobody is one number in a data class's field too


class Row:
	var player := -1


var row := Row.new()
var leader := 0


#@on(Simulated.player_joined)
func _on_joined(player: int) -> void:
	row.player = player


#@simulate
func _step(_delta: float) -> void:
	leader = row.player
