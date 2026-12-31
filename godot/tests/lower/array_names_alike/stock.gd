class_name Stock
extends SimulatedIdentity
# Functions named as Pile's are, which are handed no object

const MOST := 9

var numbers: Array[int] = []
var drawn: Array[int] = [4, 5]
var hp := 3


#@simulate
func _tick(_delta: float) -> void:
	put(numbers)
	add(numbers, hp)
	add(numbers, MOST)
	for one in drawn:
		add(numbers, one)


func put(list: Array[int]) -> void:
	list.append(4)


func add(list: Array[int], n: int) -> void:
	n += 1
	list.append(n)
