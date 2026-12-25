class_name KidSeat
extends Seat

var height := 1.0


func _ready() -> void:
	Simulated.on(Events.reset, _on_kid_reset)


func _on_kid_reset() -> void:
	if taken:
		free_seats += 1
	height = 0.5
