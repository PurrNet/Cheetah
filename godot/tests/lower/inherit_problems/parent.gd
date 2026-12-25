class_name Parent
extends SimulatedIdentity

var hp := 3


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.command(zap).with_sender()


func _step(_delta: float) -> void:
	hp += 1


func heal() -> void:
	hp += 1


# A command reaching heal(), which Child writes again: a command isn't copied for a child
func zap(_sender: int) -> void:
	heal()
