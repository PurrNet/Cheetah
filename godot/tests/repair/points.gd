class_name RepairPoints
extends SimulatedSystem

# Test-only: what a node's component counts.


#@simulate
static func count(health: RepairHealth) -> void:
	health.points += 2
