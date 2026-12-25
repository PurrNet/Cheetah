class_name Ledger
extends SimulatedIdentity

# Test-only, in purr_godot_bench_tick's second build (run.cmake): long lists of a node, one element of each changed a tick

var beats := 0
var heights: PackedFloat32Array
var points: PackedVector3Array
var marks: Array[int]


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if beats == 0:
		for i in range(4096):
			heights.append(float(i))
			points.append(Vector3(float(i), 0.0, 1.0))
			marks.append(i)
	beats += 1
	heights[beats % 4096] = float(-beats)
	points[beats % 4096] = Vector3(0.0, float(beats), 0.0)
	marks[beats % 4096] = -beats
