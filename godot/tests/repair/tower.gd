class_name RepairTower
extends SimulatedIdentity

# Test-only: what this machine's code frees (play.gd): one of the scene, and one code makes. It moves each tick.

var ticks := 0
var _came := 0   # this machine's: how often this node heard its object come


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.local(spawned, _hear)


func _step(_delta: float) -> void:
	ticks += 1
	position += Vector3(0.0, 0.0, 0.01)


func _hear() -> void:
	_came += 1
