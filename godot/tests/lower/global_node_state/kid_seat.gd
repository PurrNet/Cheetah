class_name KidSeat
extends Seat

var height := 1.0


#@on(Events.reset)
func _on_kid_reset() -> void:
	if taken:
		free_seats += 1
	height = 0.5
