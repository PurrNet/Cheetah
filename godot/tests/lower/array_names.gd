class_name ArrayNames
extends SimulatedIdentity

var hand: Array[int] = [3, 1, 2]
var last: Array[int] = []
var scores: Dictionary[int, int] = {}
var total := 0
var held := Box.new()
var boxes: Array[Box] = [Box.new(), Box.new()]


#@simulate
func _tick(_delta: float) -> void:
	var seen := hand   # a second name, and nothing changes either: a copy says the same
	total += seen[0]
	var kept := hand   # a second name for as long as it lives
	kept.append(4)
	total += hand.size()
	var table := scores
	table[total] = 1
	last = hand   # the old hand is let go at once
	hand = []
	last.append(9)
	grow(hand)
	drain(last, 3)
	for card in last:   # changed as it goes
		if card == 9:
			last.append(total)
	total += held.top_up_own() + boxes[0].top_up(boxes[0].cards)   # an object that is handed its own array


func grow(cards: Array[int]) -> void:
	cards.append(5)
	var more := cards
	more.append(6)


# Read while the field it's given is changed
func drain(cards: Array[int], down_to: int) -> void:
	while cards.size() > down_to:
		last.pop_back()


# ...which its function changes by its parameter, and what else it holds by its own names
class Box:
	var cards: Array[int] = [3, 1, 2]
	var count := 0

	func top_up(list: Array[int]) -> int:
		list.append(7)
		count += 1
		return list.size()

	func top_up_own() -> int:
		var mine := cards
		mine.append(8)
		return top_up(cards) + cards.size()
