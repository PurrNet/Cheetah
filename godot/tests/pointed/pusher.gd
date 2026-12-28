class_name RigPusher
extends SimulatedIdentity

# Test-only: moves a plain node and a ledge that have no script, and has a turret made (rig.tscn)

@export var rail: Node3D
@export var ledge: StaticBody3D
@export var turret: PackedScene
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		rail.position += Vector3(0, 0, 4)
		ledge.position += Vector3(0, 0, 4)
	if ticks == 40:
		var made := turret.instantiate() as RigTurret
		made.position = Vector3(0, 0, 60)
		get_parent().add_child(made)
