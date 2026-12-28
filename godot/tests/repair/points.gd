class_name RepairPoints
extends SimulatedSystem

# Test-only: what a tower's component counts.


#@simulate
static func count(_tower: RepairTower, health: RepairHealth) -> void:
	health.points += 2
