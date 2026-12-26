class_name RigLever
extends SimulatedIdentity

# Test-only: moves a wall and a slab that have no script, and has a cart made (rig.tscn)

@export var wall: StaticBody3D
@export var slab: AnimatableBody3D
@export var cart: PackedScene
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		wall.position += Vector3(0, 0, 4)
		slab.position += Vector3(0, 0, 4)
	if ticks == 40:
		var made := cart.instantiate() as RigCart
		made.position = Vector3(0, 0, 60)
		get_parent().add_child(made)
