class_name RigLever2D
extends SimulatedIdentity2D

# Test-only: moves a wall and a slab that have no script, and has a cart made (rig2d.tscn)

@export var wall: StaticBody2D
@export var slab: AnimatableBody2D
@export var cart: PackedScene
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		wall.position += Vector2(200, 0)
		slab.position += Vector2(200, 0)
	if ticks == 40:
		var made := cart.instantiate() as RigCart2D
		made.position = Vector2(0, 3000)
		get_parent().add_child(made)
