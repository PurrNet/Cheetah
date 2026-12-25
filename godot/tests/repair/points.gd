class_name RepairPoints
extends SimulatedSystem

# Test-only: what a tower's component counts.


static func _ready() -> void:
	Simulated.on(Simulated.tick, count)


static func count(_tower: RepairTower, health: RepairHealth) -> void:
	health.points += 2
