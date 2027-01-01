class_name ArraysMade
extends SimulatedIdentity

# Where Godot makes a new array: `+=` gives a variable one of its own, and a Packed array made of an Array, or an Array of a
# Packed one, is a copy. In a loop `+=` copies once, as nothing else can have the new one yet. And a match's guard that gives
# the variable another array leaves the names its pattern took

class Hand:
	var cards: Array[int] = [1]

var hand: Array[int] = [1]
var shown: Array[int] = [2]
var bytes: PackedInt32Array = [3]
var hands: Array[Hand] = [Hand.new()]
var at := 0
var said := 0


func turn() -> int:
	at += 1
	hand.append(at)
	return 0


func filled(items: PackedInt32Array) -> int:
	items.append(9)
	return items.size()


func given() -> Array[int]:
	return bytes


func swapped() -> bool:
	hand = [7, 8, 9]
	return true


#@simulate
func _step(_delta: float) -> void:
	shown = hand
	hand += [2]
	hand += shown
	said = shown.size()

	for i in 3:
		shown += [i]
	for i in 3:
		if i == 1:
			said += shown.size()
			continue
		shown += [i, turn()]
	hands[turn()].cards += [4]

	bytes = PackedInt32Array(hand)
	bytes = hand
	said += filled(hand) + given().size()
	var mine: PackedInt32Array = shown
	mine.append_array(hand)
	said += mine.size() + shown.size()

	match hand:
		[_, var second, ..] when swapped():
			said += second
