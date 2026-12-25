class_name Dice
extends SimulatedIdentity

# Deterministic match random: randf(), randi(), randf_range(from, to), randi_range(from, to)

var unit := 0.0
var raw := 0
var spread := 0.0
var face := 0
var bound := 6


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	unit = randf()
	raw = randi()
	spread = randf_range(-1.5, 2.5)
	face = randi_range(1, 6)
	var span := randi_range(0, bound - 1)
	raw += span + helper_roll(bound)


func helper_roll(max_val: int) -> int:
	return randi_range(1, max_val)
