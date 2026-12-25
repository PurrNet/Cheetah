class_name RigLever2D
extends SimulatedIdentity2D

# Test-only: takes a hollow polygon away from under the ball in it (rig2d.tscn)

@export var hull: CollisionPolygon2D
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		hull.disabled = true
