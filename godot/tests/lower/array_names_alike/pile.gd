class_name Pile
extends SimulatedIdentity

var held := Box.new()
var total := 0


#@simulate
func _tick(_delta: float) -> void:
	put(held.cards, held)
	total += add(held.cards, held)


# Handed an object and its own array, and both change
func put(list: Array[int], box: Box) -> void:
	box.cards.append(list.size())


# ...and here neither does
func add(list: Array[int], box: Box) -> int:
	return list.size() + box.cards.size()


class Box:
	var cards: Array[int] = [1]
