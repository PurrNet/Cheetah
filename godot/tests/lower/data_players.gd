class_name Board
extends SimulatedIdentity

# A player kept in a data class's field, as in a node's own (player_field.gd)


class Row:
	var player := 0
	var score := 0
	var helpers: Array[int] = []
	var rival := -1

	func give(to: int) -> void:
		player = to


class Seat:
	var sitter := 0
	var before := -1

	func _init(who: int, had := -1) -> void:
		sitter = who
		before = had


var rows: Array[Row] = []
var best: Row = Row.new()
var by_name: Dictionary[int, Row] = {}
var leader := 0
var seat := Seat.new(0)


#@on(Simulated.player_joined)
func _on_joined(player: int) -> void:
	var row := Row.new()
	row.player = player
	row.helpers.append(player)
	rows.append(row)
	best.player = player
	by_name[player] = Row.new()
	by_name[player].player = player
	seat = Seat.new(player)


#@on(Simulated.player_left)
func _on_left(player: int) -> void:
	if best.rival == -1:
		best.rival = player
	for row in rows:
		if row.player == player:
			row.player = 0
	if rows.size() > 0:
		rows[0].give(player)
		leader = rows[0].player


func score_of(player: int) -> int:
	for row in rows:
		if row.player == player:
			return row.score
	return 0


#@simulate
func _step(_delta: float) -> void:
	if best.player != 0:
		best.score = score_of(best.player)
	if best.rival != -1 and rows.is_empty():
		best.rival = -1


func _process(_delta: float) -> void:
	if best.rival != -1 and rows.size() > 0 and rows[0].player != 0:
		print(best.rival)
