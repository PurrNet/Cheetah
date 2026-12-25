class_name OrderProblems
extends SimulatedIdentity

var x := 0.0


func _ready() -> void:
	Simulated.on(tick, _both).before(Stages.TICK).after(Stages.TICK)


func _both(delta: float) -> void:
	x += delta
