class_name RigPusher2D
extends SimulatedIdentity2D

# Test-only: moves a plain node and a ledge that have no script, and has a turret made (rig2d.tscn)

@export var rail: Node2D
@export var ledge: StaticBody2D
@export var turret: PackedScene
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		rail.position += Vector2(0, 40)
		ledge.position += Vector2(0, 40)
	if ticks == 40:
		var made := turret.instantiate() as RigTurret2D
		made.position = Vector2(0, 600)
		get_parent().add_child(made)
