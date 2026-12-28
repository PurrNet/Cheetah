class_name Thing
extends SimulatedIdentity

var count := 0


func _ready() -> void:
	Simulated.command(add).with_sender()


func add(_sender: int, amount: int) -> void:
	count += amount


func reset() -> void:
	count = 0
