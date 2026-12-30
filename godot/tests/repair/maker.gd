class_name RepairMaker
extends SimulatedIdentity

# Test-only: makes a crate (crate.tscn) and a scout (scout.tscn) as the match begins, and takes everything away when it's told to.

@export var crate_scene: PackedScene
@export var scout_scene: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 3:
		var crate := crate_scene.instantiate() as RepairTower
		crate.position = Vector3(-10.0, 0.0, 0.0)
		add_sibling(crate)
		var scout := scout_scene.instantiate() as RepairOgre
		add_sibling(scout)


# Takes the crates' lids off, and the crates away
#@command @sender
func split(_sender: int) -> void:
	for tower: RepairTower in Simulated.find_all(RepairTower):
		if tower.lid != null:
			tower.lid.reparent(null)
			tower.queue_free()


#@command @sender
func clear(_sender: int) -> void:
	for tower: RepairTower in Simulated.find_all(RepairTower):
		tower.queue_free()
