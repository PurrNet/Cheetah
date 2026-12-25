class_name Mover
extends SimulatedIdentity

# Test-only, in purr_godot_demo's arena with a Rider nested under it: it slides along x, and the Rider rides along.

# What the player's input last said (hot_reload.gd sets it once)
var turned := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float, steer: Steer) -> void:
	turned = steer.turn
	position.x += delta
