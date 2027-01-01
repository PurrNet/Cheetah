class_name GivenProblems
extends SimulatedIdentity

var steps: Array[int] = []
var packed: PackedInt32Array = []
var paths: Dictionary[int, PackedInt32Array] = {}


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	var rows := [steps, packed]
	var path: PackedInt32Array = rows[0]
	path.append(1)
	paths.set(0, steps)
	steps.set(0, 3)
