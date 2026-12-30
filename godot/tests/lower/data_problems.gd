class_name Shelf
extends SimulatedIdentity

class Box:
	var count := 1
	var tags: Array[int] = []

	func pour(into: Box) -> void:
		into.count += count
		count = 0


var boxes: Array[Box] = []
var held: Box
var spare: Array[Box] = []


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	held = boxes[0]
	spare.append(boxes[1])
	spare = boxes
	var made := Box.new()
	boxes.append(made)
	made.count = 2
	var same := Box.new()
	for i in 3:
		boxes.append(same)
	var first := boxes[0]
	boxes.remove_at(0)
	first.count += 1
	var second := boxes[0]
	shuffle_all()
	second.count += 1
	if boxes[0] == boxes[1]:
		held = null
	if boxes.has(held):
		held = null
	boxes.erase(first)
	boxes[0] = null
	first = boxes[1]


func shuffle_all() -> void:
	boxes.shuffle()


func found(count: int) -> Box:
	for box in boxes:
		if box.count == count:
			return box
	return null


func both(box: Box) -> int:
	boxes[0].count += 1
	return box.count


func gone(box: Box) -> void:
	box.count = 0
	boxes.clear()


func ends() -> void:
	gone(boxes[0])


func same_place(n: int) -> void:
	var box := boxes[0]
	boxes[0x0] = Box.new()
	box.count += 1
	var other := boxes[1]
	boxes[0b10] = Box.new()
	other.count += 1
	boxes[1 + n] = Box.new()
	other.count += 1
