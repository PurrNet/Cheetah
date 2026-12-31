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


func given() -> Array[int]:
	return hand


func drawn() -> int:
	hand.append(4)
	return hand.size()


func keep(cards: Array[int]) -> void:
	last = cards
	last.append(1)
