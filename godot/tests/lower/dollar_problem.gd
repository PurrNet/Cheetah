class_name DollarProblem
extends SimulatedIdentity


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	var s := $Sprite
