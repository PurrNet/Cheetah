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
	boxes.reverse()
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


class Spot:
	var at := Vector2(1, 2)


var spots: Array[Spot] = []


func either(first: bool) -> void:
	(boxes[0] if first else boxes[1]).count = 2
	(spots[0] if first else spots[1]).at.x = 2.0
