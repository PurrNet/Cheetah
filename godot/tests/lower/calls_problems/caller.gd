class_name Caller
extends SimulatedIdentity

var keeper: Keeper
var anyone: Node3D
var total := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	total = keeper.lose()
	keeper.shout()
	total += keeper.worth()
	total += anyone.worth()
	keeper._mend()
	keeper.vanish()
	keeper.history.append(1)
