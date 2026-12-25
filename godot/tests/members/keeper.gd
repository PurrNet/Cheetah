class_name Keeper
extends SimulatedIdentity

# Test-only: a member (member.gd) that walks, and holds a list that never changes, as a unit does its inventory

var number := 0
var walking := true
var steps := 0
var health := 100.0
var marks: Array[int] = []


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if marks.is_empty():
		for i in range(16):
			marks.append(number + i)
	steps += 1
	position += Vector3(0.0, 0.0, 0.01)
