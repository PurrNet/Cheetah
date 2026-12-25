class_name RigLever
extends SimulatedIdentity

# Test-only: opens a bridge under the ball on it and shuts it again, then has a crate made over it (rig.tscn)

@export var deck: CollisionShape3D
@export var crate: PackedScene
var ticks := 0
var open := false   # as simulated code reads it back


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		deck.disabled = true
	if ticks == 90:
		deck.set_deferred("disabled", false)
	if ticks == 100:
		var made := crate.instantiate() as RigCrate
		made.position = Vector3(0, 7, 0)
		get_parent().add_child(made)
	open = deck.disabled
