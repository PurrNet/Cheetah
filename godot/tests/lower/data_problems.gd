class_name Shelf
extends SimulatedIdentity
# What an array of a data class can't do

class Box:
	var count := 1


var boxes: Array[Box] = []
var spare: Array[Box] = []
var by_id: Dictionary[int, Box] = {}
var held: Box = null


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	boxes[0] = null
	boxes.resize(4)
	if boxes == spare:   # (Godot compares what is in them)
		boxes.clear()
	if [boxes].has(spare):
		boxes.clear()
	spare.append(by_id.get(4))
	var last := held
	spare.append(last)
	spare = [Box.new(), held]
