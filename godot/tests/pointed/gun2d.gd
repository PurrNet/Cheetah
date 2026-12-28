class_name RigGun2D
extends SimulatedIdentity2D

# Test-only: reads the places of plain nodes its fields are set to (rig2d.tscn), and rises with the marker under it

@export var muzzle: Marker2D
@export var tip: Marker2D
@export var spots: Array[Node2D]
@export var zone: Area2D
var ticks := 0
var fired := Vector2.ZERO
var tipped := Vector2.ZERO
var lid := Vector2.ZERO
var marked := Vector2.ZERO
var zoned := Vector2.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 20:
		position.y += 30.0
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
