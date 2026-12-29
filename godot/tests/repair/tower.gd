class_name RepairTower
extends SimulatedIdentity

# Test-only: what this machine's code frees (play.gd): one of the scene, and one code makes. It moves each tick.

@export var lid: RepairLamp   # the crate's
var ticks := 0
var _came := 0   # this machine's: how often this node heard its object come


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	position += Vector3(0.0, 0.0, 0.01)


#@on(spawned) @local
func _hear() -> void:
	_came += 1
