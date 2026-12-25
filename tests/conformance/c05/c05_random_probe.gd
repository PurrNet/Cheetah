class_name C05RandomProbe
extends SimulatedIdentity

# C05_determinism_math — Godot (GDScript) match Random probe.
# Loaded alongside c05.gd (Godot uses one class_name per .gd file).
# Exercises deterministic match Random via randf() -> Random.NextFloat() with --seed 12345.

var sum: float = 0.0
var lastRoll: float = 0.0
var rolls: int = 0


func _ready() -> void:
	Simulated.on(tick, Tick)


func Tick(_delta: float) -> void:
	var r: float = randf()
	lastRoll = r
	sum = sum + r * sqrt(float(rolls + 1))
	rolls += 1
