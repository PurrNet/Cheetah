class_name RigGun
extends SimulatedIdentity

# Test-only: reads the places of plain nodes its fields are set to (rig.tscn), and rises with the marker under it

@export var muzzle: Marker3D
@export var tip: Marker3D
@export var spots: Array[Node3D]
@export var zone: Area3D
var ticks := 0
var fired := Vector3.ZERO
var tipped := Vector3.ZERO
var lid := Vector3.ZERO
var marked := Vector3.ZERO
var zoned := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 20:
		position.y += 3.0
	if muzzle != null:
		fired = muzzle.global_position
	if tip != null:
		tipped = tip.global_position
	if spots[0] != null:
		lid = spots[0].global_position
	if spots[1] == null and spots[2] != null:
		marked = spots[2].global_position
	if zone != null:
		zoned = zone.global_position
