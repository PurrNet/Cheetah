class_name Pinger
extends SimulatedIdentity

signal hit(by: int)

var other: Pinger


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(Events.done, _done)


func _step(_delta: float) -> void:
	Events.missing.emit()
	other.done.emit()


func _done(extra: int) -> void:
	other = null
