class_name Modules
extends SimulatedIdentity

enum Season { SPRING, SUMMER, AUTUMN, WINTER }

const DAY := 60


class Plot:
	var age := 0

	func _init(at: int) -> void:
		age = at
