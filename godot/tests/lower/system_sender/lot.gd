class_name Lot
extends SimulatedIdentity

signal requested(player: int, amount: int)

var buyer := 0
var price := 0


func _ready() -> void:
	Simulated.command(bid).with_sender()


func bid(sender: int, amount: int) -> void:
	requested.emit(sender, amount)
