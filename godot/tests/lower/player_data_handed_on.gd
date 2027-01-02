class_name Board
extends SimulatedIdentity

# A player handed on from field to field of a data class, however many

class Row:
	var who0 := 0
	var who1 := 0
	var who2 := 0
	var who3 := 0
	var who4 := 0
	var who5 := 0
	var who6 := 0
	var who7 := 0
	var who8 := 0
	var who9 := 0


var row := Row.new()


#@command @sender
func play(sender: int) -> void:
	row.who0 = sender
	row.who1 = row.who0
	row.who2 = row.who1
	row.who3 = row.who2
	row.who4 = row.who3
	row.who5 = row.who4
	row.who6 = row.who5
	row.who7 = row.who6
	row.who8 = row.who7
	row.who9 = row.who8
