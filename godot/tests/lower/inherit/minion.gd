class_name Minion
extends Enemy

# A child by its class name that writes only a helper again: Enemy's code runs for it, with this heal where it calls
# heal (Enemy's _tick and mend copied as Minion's); a Boss is found as an Enemy

var lane := 1


func _ready() -> void:
	Simulated.on(early_spawned, _setup)


func heal() -> void:
	hp += 2


func _setup() -> void:
	for e: Enemy in Simulated.find_all(Boss):
		lane = e.hp
