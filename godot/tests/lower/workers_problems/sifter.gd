class_name Sifter
extends SimulatedSystem

# A SimulatedSystem's `static func _ready()` is read by the build for its bindings, and nothing runs it: a worker's
# priority set there would never be set (PGD0110). gauge.gd starts the worker.

static func _ready() -> void:
	Simulated.worker_priority(sift, Simulated.BACKGROUND)


static func sift(n: int) -> int:
	return n + 1
