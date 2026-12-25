class_name Bell
extends SimulatedIdentity

# A worker can't call a view call, which the match sends (PGD0109)

var _rung := 0


func _ready() -> void:
	Simulated.view_call(_ring)


func _ring(times: int) -> void:
	_rung = times


func _process(_delta: float) -> void:
	await Simulated.worker(count, 3)


func count(n: int) -> int:
	_ring(n)
	return n
