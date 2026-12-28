class_name RepairMaker
extends SimulatedIdentity

# Test-only: makes a crate (crate.tscn) as the match begins, and takes everything away when it's told to.

@export var crate_scene: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 3:
		var crate := crate_scene.instantiate() as RepairTower
		crate.position = Vector3(-10.0, 0.0, 0.0)
		add_sibling(crate)


#@command @sender
func clear(_sender: int) -> void:
	for tower: RepairTower in Simulated.find_all(RepairTower):
		tower.queue_free()
