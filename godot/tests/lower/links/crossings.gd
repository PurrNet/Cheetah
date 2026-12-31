class_name Crossings
extends SimulatedSystem


#@simulate
static func _shut(gate: Gate) -> void:
	if gate.open:
		gate.over.enabled = false


#@on(PurrNavigationAgent3D.link_reached)
static func _count(details: Dictionary, leaper: Leaper) -> void:
	leaper.ladders += 1
	leaper.landed = details.link_exit_position


#@on(PurrNavigationAgent3D.waypoint_reached)
static func _heard(details: Dictionary, leaper: Leaper) -> void:
	leaper.landed = details.position
