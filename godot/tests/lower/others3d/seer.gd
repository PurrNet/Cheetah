class_name Seer
extends SimulatedIdentity

var other: Seer
var hits := 0
var size := 0.0

func _ready() -> void:
	Simulated.on(tick, _look)

func _look(_delta: float) -> void:
	size = other.chunk_size()
	hits += other.many()

func chunk_size() -> float:
	return Chunks.size

func many() -> int:
	hits += 1
	return hits + int(Chunks.size) + randi_range(0, 3)
