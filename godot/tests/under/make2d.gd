class_name RigMake2D
extends SimulatedIdentity2D

# Test-only: makes nodes beside itself, placed on the plain node they're under (rig2d.tscn) and in the world: two that hold a
# body, and two that are one

@export var crate: PackedScene
@export var slab: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 3:
		var near := crate.instantiate() as RigShard2D
		near.position = Vector2(5, 2)
		add_sibling(near)
	if ticks == 4:
		var far := crate.instantiate() as RigShard2D
		add_sibling(far)
		far.global_position = Vector2(60, 10)
	if ticks == 5:
		var on := slab.instantiate() as RigSlab2D
		on.position = Vector2(5, 12)
		on.rotation = 0.3
		add_sibling(on)
		var off := slab.instantiate() as RigSlab2D
		add_sibling(off)
		off.global_position = Vector2(-60, 10)
