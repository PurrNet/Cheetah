class_name Medic
extends SimulatedSystem

# A system's component: the node's own class's helper runs, and it may use what the system doesn't name


#@simulate
static func _care(unit: Unit) -> void:
	if unit.strength() < 5:
		unit.heal(1)
