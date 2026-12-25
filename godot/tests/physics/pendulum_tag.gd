class_name PendulumTag
extends SimulatedIdentity

# Test-only: a simulated node nested under pendulum.tscn's root, which counts its ticks.

@export var of: PendulumWeight
var ticks := 0
var hangs_from := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if of != null:
		hangs_from = of.weight
