class_name Race
extends SimulatedIdentity

var lap := 0


func _ready() -> void:
	Simulated.on(tick, _run)


func _run(_delta: float) -> void:
	lap += 1
	Match.finish(lap)
	Match.stop()
	Simulated.view(func(): Match.finish())
