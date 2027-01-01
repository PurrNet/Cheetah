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
	given()[given().size() - 1] = 3
	pairs(4)[0].x += 2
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


var way: PackedVector3Array


#@simulate
func _walk(_delta: float) -> void:
	Navigation.find_path(Vector3.ZERO, Vector3.ONE, corners(), 1)   # fills what another call gives


func corners() -> PackedVector3Array:
	return way


func pairs(x: int) -> Array[Vector2i]:
	return [Vector2i(x, x)]


class Box:
	var cards: Array[int] = [3, 1, 2]

	func turned(list: Array[int]) -> int:   # `list` still has the old array then, and the field a new one
		cards.append(1)
		cards = []
		return list.size()

	func turn() -> int:
		return turned(cards)


var box := Box.new()
