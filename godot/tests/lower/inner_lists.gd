class_name Table
extends SimulatedIdentity

# Every way an array changes itself, of one a data class in an array, a dictionary or a local has

class Hand:
	var cards: Array[int] = []
	var worth := 0

class Seat:
	var hand := Hand.new()

var hands: Array[Hand] = []
var named: Dictionary[int, Hand] = {}
var seats: Array[Seat] = []
var got := 0


#@simulate
func _t(_delta: float) -> void:
	if hands.is_empty():
		hands.append(Hand.new())
		named[3] = Hand.new()
		seats.append(Seat.new())
	hands[0].cards.append_array([4, 1, 3, 2, 9])
	hands[0].cards.sort()
	got = hands[0].cards.pop_back()
	got += hands[0].cards.pop_front()
	got += hands[0].cards.pop_at(1)
	hands[0].cards.sort_custom(func(a: int, b: int) -> bool: return a > b)
	hands[0].cards.reverse()
	hands[0].cards.shuffle()
	hands[0].cards.fill(7)
	named[3].cards.append_array(hands[0].cards)
	got += named[3].cards.pop_back()
	named[3].cards.sort()
	seats[0].hand.cards.append_array([1, 2])
	got += seats[0].hand.cards.pop_front()
	seats[0].hand.cards.reverse()
	for hand: Hand in hands:
		hand.cards.sort()
		if hand.cards.size() > 1:
			got += hand.cards.pop_back()
	var last := hands[hands.size() - 1]
	last.cards.reverse()
	got += last.cards.pop_back()
	last.worth = got
