class_name LinkedCar
extends SimulatedRigidBody2D

# Test-only: a body that moves, with a LinkedGun under it that holds it and that it holds: one in rig.tscn, and one in
# car.tscn, which LinkedMaker's code makes, turned; that one has a LinkedWheel too, and goes after 40 ticks.

@export var weapon: LinkedAmmunition
@export var ends := false

var ticks := 0
var loaded := 0
var beginnings := 0


func _ready() -> void:
	Simulated.on(early_spawned, _begin)
	Simulated.on(tick, _step)


func _begin() -> void:
	beginnings += 1


func _step(_delta: float) -> void:
	ticks += 1
	linear_velocity = Vector2(60, 0)
	loaded = weapon.rounds if weapon else -1
	if ends and ticks == 40:
		queue_free()
