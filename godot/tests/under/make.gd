class_name RigMake
extends SimulatedIdentity

# Test-only: makes nodes beside itself, placed on the plain node they're under (rig.tscn) and in the world: two that hold a
# body, and two that are one

@export var crate: PackedScene
@export var slab: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 3:
		var near := crate.instantiate() as RigShard
		near.position = Vector3(0.5, 0.2, 0)
		add_sibling(near)
	if ticks == 4:
		var far := crate.instantiate() as RigShard
		add_sibling(far)
		far.global_position = Vector3(6, 0, 1)
	if ticks == 5:
		var on := slab.instantiate() as RigSlab
		on.position = Vector3(0.5, 0.2, 1)
		on.quaternion = Quaternion(Vector3.UP, 0.3)
		add_sibling(on)
		var off := slab.instantiate() as RigSlab
		add_sibling(off)
		off.global_position = Vector3(-6, 0, 1)
