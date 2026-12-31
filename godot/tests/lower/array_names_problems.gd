class_name ArrayNamesProblems
extends SimulatedIdentity

var hand: Array[int] = [3, 1, 2]
var last: Array[int] = []
var scores: Dictionary[int, int] = {}
var best: Dictionary[int, int] = {}


#@simulate
func _tick(_delta: float) -> void:
	last = hand   # two fields for one array
	hand.append(1)
	var one := hand if hand.size() > 4 else last   # which one is known only as it runs
	one.append(2)
	given().append(3)
	best = scores
	best[1] = 2
	keep(hand)
	given().append(drawn())
	box.turn()


func given() -> Array[int]:
	return hand


func drawn() -> int:
	hand.append(4)
	return hand.size()


func keep(cards: Array[int]) -> void:
	last = cards
	last.append(1)


class Box:
	var cards: Array[int] = [3, 1, 2]

	func turned(list: Array[int]) -> int:   # `list` still has the old array then, and the field a new one
		cards.append(1)
		cards = []
		return list.size()

	func turn() -> int:
		return turned(cards)


var box := Box.new()
