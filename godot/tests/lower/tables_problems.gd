class_name TablesProblems
extends SimulatedIdentity

const COSTS := {1: 50}
const NAMES := ["axe", "bow"]
const MIXED := {1: 50, "two": 2}
const NONE := {}

var owners: Dictionary[PlayerID, int] = {1: 2}


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	COSTS.erase(1)
	NAMES.append("sword")
	TablesProblems.NAMES.clear()
