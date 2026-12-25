class_name Target
extends SimulatedIdentity

var hp := 10
var _v := 0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.command(send_names).with_sender()
	Simulated.command(send_packed_names).with_sender()


func _step(_delta: float) -> void:
	Simulated.view(func(): hp = 0)
	Simulated.view(func(): _v = 1, true)


func send_names(_sender: int, names: Array[String]) -> void:
	hp += names.size()


func send_packed_names(_sender: int, names: PackedStringArray) -> void:
	hp += names.size()
